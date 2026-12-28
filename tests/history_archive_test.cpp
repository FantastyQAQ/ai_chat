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
#include <private/qzipreader_p.h>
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
    /**
     * @brief       导出覆盖同名目标 ZIP 中途失败时，原有目标 ZIP 字节完全不变
     *
     * @return      none
     * @doxygen_sig_fp c4947d30e50f4e78
     */
    void failed_overwrite_keeps_existing_zip();
    /**
     * @brief       验证未引用图片条目被跳过且会话正常导入
     *
     * @return      none
     * @doxygen_sig_fp 387eb33e9c22aab3
     */
    void unreferenced_image_entry_is_skipped();
    /**
     * @brief       恢复缺失原目录的孤儿备份并清理孤儿暂存目录
     *
     * @return      none
     * @doxygen_sig_fp d217ad794d19bb67
     */
    void recover_interrupted_backups_restores_missing_dirs();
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

/**
 * @brief       复制源 ZIP 的全部文件条目到目标 ZIP，并可追加一个自定义条目
 * @param[in]   {src_zip} const QString& 源 ZIP 路径
 * @param[in]   {dst_zip} const QString& 目标 ZIP 路径
 * @param[in]   {extra_path} const QString& 额外条目名（可为空）
 * @param[in]   {extra_data} const QByteArray& 额外条目内容
 * @return      写入成功返回 true
 * @doxygen_sig_fp d0f36eb40c96fdde
 */
bool rewrite_zip_with_extra(const QString &src_zip, const QString &dst_zip,
                            const QString &extra_path, const QByteArray &extra_data)
{
    QZipReader reader(src_zip);
    if (reader.status() != QZipReader::NoError)
        return false;
    QZipWriter writer(dst_zip);
    writer.setCompressionPolicy(QZipWriter::NeverCompress);
    for (const QZipReader::FileInfo &info : reader.fileInfoList()) {
        if (info.isDir)
            continue;
        writer.addFile(info.filePath, reader.fileData(info.filePath));
    }
    if (!extra_path.isEmpty())
        writer.addFile(extra_path, extra_data);
    writer.close();
    return writer.status() == QZipWriter::NoError;
}

/**
 * @brief       读取文件全部字节内容
 *
 * @param[in]   {path} const QString& 文件路径
 * @return      文件字节内容
 * @doxygen_sig_fp 6a5ee600511c8794
 */
QByteArray read_all_bytes(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.readAll();
}

} // namespace

/**
 * @brief       导出覆盖同名目标 ZIP 中途失败时，原有目标 ZIP 字节完全不变
 * @return      none
 * @doxygen_sig_fp 5a7ef65a1bb4f1a9
 */
void HistoryArchiveTest::failed_overwrite_keeps_existing_zip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());

    Session first = store.create_session();
    first.title = QStringLiteral("首次导出");
    first.messages.append(make_message(QStringLiteral("u1"), QStringLiteral("user"), QStringLiteral("你好")));
    QVERIFY(store.save_session(first));

    const QString zip = QDir(dir.path()).filePath(QStringLiteral("export.zip"));
    QString error;
    QVERIFY2(HistoryArchive::export_to_file(store, zip, &error), qPrintable(error));
    const QByteArray original_bytes = read_all_bytes(zip);
    QVERIFY(!original_bytes.isEmpty());

    // 构造一次必然失败的覆盖导出：附件 localPath 指向一个存在的目录（QFileInfo::exists 为真，
    // 但 QFile 不能以只读方式打开目录），使 write_zip 在读取图片原件阶段失败
    const QString dir_as_image = QDir(dir.path()).filePath(QStringLiteral("not_a_file.png"));
    QVERIFY(QDir().mkpath(dir_as_image));
    Session broken = first;
    broken.title = QStringLiteral("第二次导出（会失败）");
    llm::Message user = make_message(QStringLiteral("u2"), QStringLiteral("user"), QStringLiteral("带图"));
    llm::MessageAttachment att;
    att.id = QStringLiteral("att-bad");
    att.name = QStringLiteral("bad.png");
    att.isImage = true;
    att.localPath = dir_as_image;
    user.attachments.append(att);
    broken.messages.append(user);
    QVERIFY(store.save_session(broken));

    error.clear();
    QVERIFY(!HistoryArchive::export_to_file(store, zip, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(QFileInfo::exists(zip));
    QCOMPARE(read_all_bytes(zip), original_bytes);
}

/**
 * @brief       归档混入未被任何消息引用的图片条目时拒绝导入，且原有数据保持不变
 * @return      none
 * @doxygen_sig_fp 9122cdef80d10194
 */
void HistoryArchiveTest::unreferenced_image_entry_is_skipped()
{
    QTemporaryDir src_dir;
    QVERIFY(src_dir.isValid());
    SessionStore src(src_dir.path());
    Session s = src.create_session();
    s.id = QStringLiteral("session-extra-test");
    s.title = QStringLiteral("归档源会话");
    s.messages.append(make_message(QStringLiteral("u1"), QStringLiteral("user"), QStringLiteral("提问")));
    QVERIFY(src.save_session(s));

    const QString valid_zip = QDir(src_dir.path()).filePath(QStringLiteral("valid.zip"));
    const QString with_extra_zip = QDir(src_dir.path()).filePath(QStringLiteral("with_extra.zip"));
    QString error;
    QVERIFY2(HistoryArchive::export_to_file(src, valid_zip, &error), qPrintable(error));

    // 与 chat-demo importArchive.ts 的 skipEntry 对齐：非当前分支/未引用原件允许存在于 ZIP 中，导入时跳过不落盘
    const QString extra_entry = QStringLiteral("chat_sessions/session-extra-test_files/unused.png");
    QVERIFY(rewrite_zip_with_extra(valid_zip, with_extra_zip, extra_entry, QByteArray("EXTRA_PNG_BYTES")));

    QTemporaryDir dst_dir;
    QVERIFY(dst_dir.isValid());
    SessionStore dst(dst_dir.path());
    const QString attachments = QDir(dst_dir.path()).filePath(QStringLiteral("attachments"));
    int count = 0;
    QVERIFY2(HistoryArchive::import_from_file(dst, attachments, with_extra_zip, &count, &error),
             qPrintable(error));
    QCOMPARE(count, 1);
    QCOMPARE(dst.list_sessions().size(), 1);

    Session imported_session;
    QVERIFY(dst.load_session(s.id, &imported_session, &error));
    QCOMPARE(imported_session.title, QStringLiteral("归档源会话"));
    QVERIFY(!QFileInfo::exists(QDir(attachments).filePath(extra_entry.mid(extra_entry.indexOf(QLatin1String("_files/")) + 7))));
    const QStringList imported_files = QDir(attachments).entryList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    QVERIFY(imported_files.isEmpty());
}

/**
 * @brief       启动恢复把原目录缺失的 .bak 备份改名还原，清理孤儿 .new 暂存目录且不误删已有目录
 * @return      none
 * @doxygen_sig_fp 9bcfaed2724554a4
 */
void HistoryArchiveTest::recover_interrupted_backups_restores_missing_dirs()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // 先构造 store 再摆放中断现场，随后显式调用恢复方法验证其行为
    SessionStore store(dir.path());

    const QString sessions_bak = QDir(dir.path()).filePath(QStringLiteral("sessions.bak-token-1"));
    const QString sessions_new = QDir(dir.path()).filePath(QStringLiteral("sessions.new-token-2"));
    const QString att_bak_when_present = QDir(dir.path()).filePath(QStringLiteral("attachments.bak-token-3"));
    const QString att_existing = QDir(dir.path()).filePath(QStringLiteral("attachments"));
    QVERIFY(QDir().mkpath(sessions_bak));
    QVERIFY(QDir().mkpath(sessions_new));
    QVERIFY(QDir().mkpath(att_bak_when_present));
    QVERIFY(QDir().mkpath(att_existing));

    const QString backup_json = QDir(sessions_bak).filePath(QStringLiteral("s1.json"));
    QVERIFY(write_file(backup_json, QByteArray("{\"id\":\"s1\"}")));
    QVERIFY(write_file(QDir(att_bak_when_present).filePath(QStringLiteral("old.txt")), QByteArray("OLD")));
    QVERIFY(write_file(QDir(att_existing).filePath(QStringLiteral("current.txt")), QByteArray("CURRENT")));

    store.recover_interrupted_backups();

    // sessions 原目录缺失：备份被改名恢复，原备份路径不再存在
    QVERIFY(QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("sessions/s1.json"))));
    QVERIFY(!QFileInfo::exists(sessions_bak));
    // 孤儿 .new 暂存目录被清理
    QVERIFY(!QFileInfo::exists(sessions_new));
    // attachments 原目录已存在：既不覆盖原目录，也不删除备份（保守保留）
    QVERIFY(QFileInfo::exists(QDir(att_existing).filePath(QStringLiteral("current.txt"))));
    QVERIFY(!QFileInfo::exists(QDir(att_existing).filePath(QStringLiteral("old.txt"))));
    QVERIFY(QFileInfo::exists(att_bak_when_present));
}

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
