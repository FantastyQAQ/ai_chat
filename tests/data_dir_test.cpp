/**
 * @file        data_dir_test.cpp
 * @brief       数据目录迁移测试：附件路径重写、目标校验与迁移后旧数据清理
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
#include "app_settings.h"
#include "session_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest/QtTest>

class DataDirTest : public QObject {
    Q_OBJECT
private slots:
    /**
     * @brief       迁移会话与附件后应重写 localPath，且可继续二次迁移
     *
     * @return      none
     */
    void migrate_copies_data_and_rewrites_local_path();
    /**
     * @brief       目标为当前目录、子目录、父目录、非空目录或文件时拒绝迁移
     *
     * @return      none
     * @doxygen_sig_fp ac31d8a5c1f3c362
     */
    void migrate_rejects_invalid_targets();
};

namespace {

/**
 * @brief       写入测试文件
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
 * @brief       将路径统一为迁移逻辑使用的正斜杠规范形式
 *
 * @param[in]   {path} const QString& 原始路径
 * @return      规范路径
 * @doxygen_sig_fp 2c11db16a6ab8cf4
 */
QString normalized(const QString &path)
{
    return QDir::cleanPath(QDir::fromNativeSeparators(path));
}

} // namespace

/**
 * @brief       迁移时会话 JSON 与附件文件应复制到新目录，localPath 重写到新目录
 *
 * @return      none
 * @doxygen_sig_fp 20b04fc43e6222b9
 */
void DataDirTest::migrate_copies_data_and_rewrites_local_path()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString oldDir = QDir(root.path()).filePath(QStringLiteral("old-data"));
    const QString newDir = QDir(root.path()).filePath(QStringLiteral("new-data"));
    const QString nextDir = QDir(root.path()).filePath(QStringLiteral("next-data"));

    const QString oldAttachDir = QDir(oldDir).filePath(QStringLiteral("attachments/att-1"));
    QVERIFY(QDir().mkpath(oldAttachDir));
    const QString oldImage = QDir(oldAttachDir).filePath(QStringLiteral("a.png"));
    QVERIFY(write_file(oldImage, QByteArray("PNGDATA")));

    SessionStore oldStore(oldDir);
    Session session = oldStore.create_session();
    session.title = QStringLiteral("迁移测试");
    session.titleLocked = true;

    llm::Message message;
    message.id = QStringLiteral("u1");
    message.role = QStringLiteral("user");
    message.text = QStringLiteral("看图");
    message.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    llm::MessageAttachment att;
    att.id = QStringLiteral("att-1");
    att.name = QStringLiteral("a.png");
    att.size = 7;
    att.mime = QStringLiteral("image/png");
    att.isImage = true;
    att.localPath = oldImage;
    message.attachments.append(att);
    session.messages.append(message);
    QVERIFY(oldStore.save_session(session));

    // 文件对话框选择的是已存在的目录，覆盖该分支
    QVERIFY(QDir().mkpath(newDir));

    QString error;
    QVERIFY2(AppSettings::migrate_data_dir(oldDir, newDir, &error), qPrintable(error));
    QVERIFY(!QFileInfo::exists(oldDir));

    SessionStore newStore(newDir);
    Session restored;
    QVERIFY2(newStore.load_session(session.id, &restored, &error), qPrintable(error));
    QCOMPARE(restored.title, QStringLiteral("迁移测试"));
    QVERIFY(restored.titleLocked);
    QCOMPARE(restored.messages.size(), 1);
    QCOMPARE(restored.messages.first().attachments.size(), 1);

    const QString rewritten = restored.messages.first().attachments.first().localPath;
    QVERIFY(QFileInfo::exists(rewritten));
    QVERIFY(normalized(rewritten).startsWith(normalized(newDir) + QStringLiteral("/attachments/")));
    QFile rewrittenFile(rewritten);
    QVERIFY(rewrittenFile.open(QIODevice::ReadOnly));
    QCOMPARE(rewrittenFile.readAll(), QByteArray("PNGDATA"));
    // Windows 上文件句柄未关闭会阻止目录改名，二次迁移前先释放
    rewrittenFile.close();

    // 再次迁移到尚不存在的目录，localPath 应继续指向最新位置
    error.clear();
    QVERIFY2(AppSettings::migrate_data_dir(newDir, nextDir, &error), qPrintable(error));
    SessionStore nextStore(nextDir);
    Session movedAgain;
    QVERIFY2(nextStore.load_session(session.id, &movedAgain, &error), qPrintable(error));
    const QString movedPath = movedAgain.messages.first().attachments.first().localPath;
    QVERIFY(QFileInfo::exists(movedPath));
    QVERIFY(normalized(movedPath).startsWith(normalized(nextDir) + QStringLiteral("/attachments/")));
    QVERIFY(!normalized(movedPath).contains(QStringLiteral("new-data")));

    // 成功迁移后不应残留 .bak-<uuid> 备份目录
    const QStringList leftovers =
        QDir(root.path()).entryList(QStringList() << QStringLiteral("*.bak-*"), QDir::Dirs | QDir::Hidden | QDir::System);
    QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(QLatin1Char(','))));
}

/**
 * @brief       非法目标目录应被拒绝，且原数据目录保持不变
 *
 * @return      none
 * @doxygen_sig_fp 77436184c8e22e07
 */
void DataDirTest::migrate_rejects_invalid_targets()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString oldDir = QDir(root.path()).filePath(QStringLiteral("old-data"));
    const QString sessionsDir = QDir(oldDir).filePath(QStringLiteral("sessions"));
    QVERIFY(QDir().mkpath(sessionsDir));
    const QString keepFile = QDir(sessionsDir).filePath(QStringLiteral("keep.json"));
    QVERIFY(write_file(keepFile, QByteArray("{}")));

    const QString nestedTarget = QDir(oldDir).filePath(QStringLiteral("inside"));
    const QString occupiedTarget = QDir(root.path()).filePath(QStringLiteral("occupied"));
    QVERIFY(QDir().mkpath(QDir(occupiedTarget).filePath(QStringLiteral("sessions"))));
    QVERIFY(write_file(QDir(occupiedTarget).filePath(QStringLiteral("sessions/x.json")), QByteArray("{}")));
    const QString fileTarget = QDir(root.path()).filePath(QStringLiteral("not-a-dir"));
    QVERIFY(write_file(fileTarget, QByteArray("x")));

    QString error;
    QVERIFY(!AppSettings::migrate_data_dir(oldDir, oldDir, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!AppSettings::migrate_data_dir(oldDir, nestedTarget, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!AppSettings::migrate_data_dir(oldDir, root.path(), &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!AppSettings::migrate_data_dir(oldDir, occupiedTarget, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!AppSettings::migrate_data_dir(oldDir, fileTarget, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!AppSettings::migrate_data_dir(oldDir, QDir::rootPath(), &error));
    QVERIFY(!error.isEmpty());

    QVERIFY(QFileInfo::exists(oldDir));
    QVERIFY(QFileInfo::exists(keepFile));
}

/**
 * @brief       运行数据目录迁移测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 033fef884d289fc1
 */
int run_data_dir_tests(int argc, char **argv)
{
    DataDirTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "data_dir_test.moc"
