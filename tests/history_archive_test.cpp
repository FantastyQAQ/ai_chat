/**
 * @file        history_archive_test.cpp
 * @brief       历史会话 ZIP 导入导出测试：往返一致、非法归档不破坏本地数据、版本过新被拒绝
 * @author      lch
 * @version     1.0
 * @date        20261223
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261223    <td>1.0       <td>lch       <td>创建
 * </table>
 */
#include "history_archive.h"
#include "session_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest/QtTest>
#include <private/qzipwriter_p.h>

class HistoryArchiveTest : public QObject {
    Q_OBJECT
private slots:
    void round_trip_keeps_sessions_and_images();
    /**
     * @brief       测试非法归档不会改动本地已有数据
     *
     * @return      none
     * @doxygen_sig_fp 088e397cb06d7238
     */
    void invalid_archive_leaves_data_untouched();
    /**
     * @brief       测试格式版本过新的归档被拒绝导入
     *
     * @return      none
     * @doxygen_sig_fp 98cad23e5d939016
     */
    void newer_version_is_rejected();
    /**
     * @brief       测试数据目录尚无 sessions 与 attachments 子目录时导入会直接新建并成功
     *
     * @return      none
     * @doxygen_sig_fp 64aa77e7e6da5065
     */
    void import_into_missing_dirs_creates_them();
};

namespace {

/**
 * @brief       构造一条本地消息
 *
 * @param[in]   {id} const QString& 消息 ID
 * @param[in]   {role} const QString& 角色
 * @param[in]   {text} const QString& 用户文本
 * @return      消息对象
 * @doxygen_sig_fp 9584aac8a9e53024
 */
llm::Message make_message(const QString &id, const QString &role, const QString &text)
{
    llm::Message m;
    m.id = id;
    m.role = role;
    m.text = text;
    m.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    return m;
}

/**
 * @brief       写入一个普通文件
 *
 * @param[in]   {path} const QString& 文件路径
 * @param[in]   {data} const QByteArray& 内容
 * @return      是否写入成功
 * @doxygen_sig_fp d6028e62b96fb904
 */
bool write_file(const QString &path, const QByteArray &data)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    return file.write(data) == data.size();
}

} // namespace

/**
 * @brief       导出后清空本地数据再导入，会话文字、思考、附件图片均应还原
 * @return      none
 * @doxygen_sig_fp 218e4181098b6cdc
 */
void HistoryArchiveTest::round_trip_keeps_sessions_and_images()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());
    const QString attachments = QDir(dir.path()).filePath(QStringLiteral("attachments"));

    const QString image_dir = QDir(attachments).filePath(QStringLiteral("att-1"));
    QVERIFY(QDir().mkpath(image_dir));
    const QString image_path = QDir(image_dir).filePath(QStringLiteral("a.png"));
    QVERIFY(write_file(image_path, QByteArray("PNGDATA")));

    Session session = store.create_session();
    session.title = QStringLiteral("测试会话");
    llm::Message user = make_message(QStringLiteral("u1"), QStringLiteral("user"), QStringLiteral("你好"));
    llm::MessageAttachment att;
    att.id = QStringLiteral("att-1");
    att.name = QStringLiteral("a.png");
    att.size = 7;
    att.isImage = true;
    att.localPath = image_path;
    user.attachments.append(att);
    llm::Message assistant = make_message(QStringLiteral("a1"), QStringLiteral("assistant"), QString());
    assistant.status = QStringLiteral("done");
    assistant.stopReason = QStringLiteral("end_turn");
    llm::MessageBlock thinking;
    thinking.type = QStringLiteral("thinking");
    thinking.text = QStringLiteral("想想");
    llm::MessageBlock text;
    text.type = QStringLiteral("text");
    text.text = QStringLiteral("回答");
    assistant.blocks = {thinking, text};
    session.messages = {user, assistant};
    QVERIFY(store.save_session(session));

    const QString zip = QDir(dir.path()).filePath(QStringLiteral("export.zip"));
    QString error;
    QVERIFY2(HistoryArchive::export_to_file(store, zip, &error), qPrintable(error));

    QVERIFY(store.delete_session(session.id));
    QDir(attachments).removeRecursively();

    int count = 0;
    QVERIFY2(HistoryArchive::import_from_file(store, attachments, zip, &count, &error), qPrintable(error));
    QCOMPARE(count, 1);

    Session restored;
    QVERIFY(store.load_session(session.id, &restored, &error));
    QCOMPARE(restored.title, QStringLiteral("测试会话"));
    QVERIFY(restored.titleLocked);
    QCOMPARE(restored.messages.size(), 2);
    QCOMPARE(restored.messages.at(0).text, QStringLiteral("你好"));
    QCOMPARE(restored.messages.at(0).attachments.size(), 1);

    const QString restored_path = restored.messages.at(0).attachments.first().localPath;
    QVERIFY(QFileInfo::exists(restored_path));
    QFile restored_file(restored_path);
    QVERIFY(restored_file.open(QIODevice::ReadOnly));
    QCOMPARE(restored_file.readAll(), QByteArray("PNGDATA"));

    const llm::Message &answer = restored.messages.at(1);
    QCOMPARE(answer.status, QStringLiteral("done"));
    QCOMPARE(answer.blocks.size(), 2);
    QCOMPARE(answer.blocks.at(0).type, QStringLiteral("thinking"));
    QCOMPARE(answer.blocks.at(0).text, QStringLiteral("想想"));
    QCOMPARE(answer.blocks.at(1).type, QStringLiteral("text"));
    QCOMPARE(answer.blocks.at(1).text, QStringLiteral("回答"));
}

/**
 * @brief       非法归档应整体失败，且不改动已有的会话与计数
 * @return      none
 * @doxygen_sig_fp f6416675571007e2
 */
void HistoryArchiveTest::invalid_archive_leaves_data_untouched()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());
    const QString attachments = QDir(dir.path()).filePath(QStringLiteral("attachments"));
    QVERIFY(store.save_session(store.create_session()));

    const QString bogus = QDir(dir.path()).filePath(QStringLiteral("bogus.zip"));
    QVERIFY(write_file(bogus, QByteArray("not a zip archive")));

    int count = 7;
    QString error;
    QVERIFY(!HistoryArchive::import_from_file(store, attachments, bogus, &count, &error));
    QVERIFY(!error.isEmpty());
    QCOMPARE(count, 7);
    QCOMPARE(store.list_sessions().size(), 1);
}

/**
 * @brief       manifest 中的格式版本高于当前版本时拒绝导入，并提示升级
 * @return      none
 * @doxygen_sig_fp daece0e71fcaf197
 */
void HistoryArchiveTest::newer_version_is_rejected()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());
    const QString attachments = QDir(dir.path()).filePath(QStringLiteral("attachments"));

    const QString zip = QDir(dir.path()).filePath(QStringLiteral("newer.zip"));
    {
        QZipWriter writer(zip);
        writer.setCompressionPolicy(QZipWriter::NeverCompress);
        writer.addFile(QStringLiteral("manifest.json"), QByteArray(R"({"export_format_version": 4})"));
        writer.close();
        QVERIFY(writer.status() == QZipWriter::NoError);
    }

    QString error;
    QVERIFY(!HistoryArchive::import_from_file(store, attachments, zip, nullptr, &error));
    QVERIFY(error.contains(QStringLiteral("过新")));
}

/**
 * @brief       数据目录尚无 sessions 与 attachments 子目录时导入应直接新建并成功
 * @return      none
 * @doxygen_sig_fp 4e8de041d2eeb758
 */
void HistoryArchiveTest::import_into_missing_dirs_creates_them()
{
    QTemporaryDir src_dir;
    QVERIFY(src_dir.isValid());
    SessionStore src(src_dir.path());
    Session session = src.create_session();
    session.title = QStringLiteral("首次导入");
    QVERIFY(src.save_session(session));

    const QString zip = QDir(src_dir.path()).filePath(QStringLiteral("export.zip"));
    QString error;
    QVERIFY2(HistoryArchive::export_to_file(src, zip, &error), qPrintable(error));

    QTemporaryDir dst_dir;
    QVERIFY(dst_dir.isValid());
    SessionStore dst(dst_dir.path());
    const QString attachments = QDir(dst_dir.path()).filePath(QStringLiteral("attachments"));
    QVERIFY(!QFileInfo::exists(dst.sessions_dir()));
    QVERIFY(!QFileInfo::exists(attachments));

    int count = 0;
    QVERIFY2(HistoryArchive::import_from_file(dst, attachments, zip, &count, &error), qPrintable(error));
    QCOMPARE(count, 1);
    QCOMPARE(dst.list_sessions().size(), 1);
    QVERIFY(QFileInfo::exists(attachments));
}

/**
 * @brief       运行历史会话导入导出测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 50dca8f9b1ea24a0
 */
int run_history_archive_tests(int argc, char **argv)
{
    HistoryArchiveTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "history_archive_test.moc"
