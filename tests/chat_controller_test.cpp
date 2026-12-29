/**
 * @file        chat_controller_test.cpp
 * @brief       聊天控制层与相关存储回归测试：按轮安全重试、latestReminder 持久化、ID 路径安全与附件清理
 * @author      lch
 * @version     1.0
 * @date        20261228
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 */
#include "chat_controller.h"

#include "llm/deepseek_adapter.h"
#include "session_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest/QtTest>
#include <memory>

namespace {

/**
 * @brief       构造指定角色与文本的消息
 * @param[in]   {role} const QString& 角色
 * @param[in]   {text} const QString& 文本
 * @param[in]   {status} const QString& 状态
 * @return      消息对象
 * @doxygen_sig_fp 9250a8f156f90c51
 */
llm::Message make_msg(const QString &role, const QString &text, const QString &status)
{
    llm::Message m;
    m.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m.role = role;
    m.text = text;
    m.status = status;
    m.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    return m;
}

/**
 * @brief       构造带一段正文的已完成助手消息
 * @param[in]   {answer_text} const QString& 回答正文
 * @return      消息对象
 * @doxygen_sig_fp 2045f216d9fe58f2
 */
llm::Message make_done_assistant(const QString &answer_text)
{
    llm::Message m = make_msg(QStringLiteral("assistant"), QString(), QStringLiteral("done"));
    m.stopReason = QStringLiteral("end_turn");
    llm::MessageBlock b;
    b.type = QStringLiteral("text");
    b.text = answer_text;
    m.blocks.append(b);
    return m;
}

/**
 * @brief       写入小型文本文件
 * @param[in]   {path} const QString& 文件路径
 * @param[in]   {data} const QByteArray& 写入内容
 * @return      写入成功返回 true
 * @doxygen_sig_fp 953c3d96cf3b44a3
 */
bool write_small_file(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    return f.write(data) == data.size();
}

} // namespace

class ChatControllerTest : public QObject {
    Q_OBJECT
private slots:
    /// 初始化隔离的临时 INI 配置路径
    void initTestCase();
    /**
     * @brief       每个测试用例前清空隔离的 INI 配置
     *
     * @return      none
     * @doxygen_sig_fp 653b01944be6c548
     */
    void init();
    /**
     * @brief       验证非末轮重试被安全门拒绝且不修改后续轮次
     *
     * @return      none
     * @doxygen_sig_fp 256dd1ef0c8cf47d
     */
    void retry_message_non_last_round_is_blocked();
    /**
     * @brief       验证末轮失败重试进入重发并正常收尾
     *
     * @return      none
     * @doxygen_sig_fp 2f1ac19dc1e2cadf
     */
    void retry_message_last_round_resends();
    /**
     * @brief       验证会话 ID 安全校验与 latestReminder 持久化
     *
     * @return      none
     * @doxygen_sig_fp 236f579d16c2f918
     */
    void session_store_sanitizes_ids_and_persists_reminder();
    /**
     * @brief       验证删除会话只清理托管附件目录
     *
     * @return      none
     * @doxygen_sig_fp ca54fdf52ccb0a40
     */
    void delete_sessions_cleans_managed_attachments();
    /**
     * @brief       验证自定义 openai-completions 协议允许图片附件内联发送并拒绝非图片附件
     *
     * @return      none
     * @doxygen_sig_fp 79982cd49f36600a
     */
    void custom_provider_images_inline();
    /**
     * @brief       验证删除 DeepSeek 账号后列表不再自动补回，且首次读取仍保留默认账号
     *
     * @return      none
     * @doxygen_sig_fp 8d1704a704dbddf3
     */
    void deepseek_provider_delete_persists();

private:
    std::unique_ptr<QTemporaryDir> m_cfg_dir;
};

/**
 * @brief       initTestCase 测试/辅助逻辑
 *
 * @return      none
 * @doxygen_sig_fp 24eaf39e7e75f80c
 */
void ChatControllerTest::initTestCase()
{
    // 将 INI 设置重定向到独立临时目录，避免读写开发者真实的 ai_chat 配置
    m_cfg_dir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_cfg_dir->isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_cfg_dir->path());
    QCoreApplication::setOrganizationName(QStringLiteral("lch_ctrl_test"));
    QCoreApplication::setApplicationName(QStringLiteral("ai_chat_ctrl_test"));
}

/**
 * @brief       每个测试用例前清空隔离的 INI 配置
 *
 * @return      none
 * @doxygen_sig_fp e9aa50b9ce26d8fa
 */
void ChatControllerTest::init()
{
    QSettings ini(QSettings::IniFormat, QSettings::UserScope,
                  QStringLiteral("lch"), QStringLiteral("ai_chat"));
    ini.clear();
    ini.sync();
}

/**
 * @brief       验证非末轮重试被安全门拒绝且不修改后续轮次
 * @return      none
 * @doxygen_sig_fp ee86b0b209511928
 */
void ChatControllerTest::retry_message_non_last_round_is_blocked()
{
    QTemporaryDir data_dir;
    QVERIFY(data_dir.isValid());
    AppSettings settings;
    settings.set_data_dir(data_dir.path());
    settings.set_api_key(QStringLiteral("test-key"));
    settings.set_base_url(QStringLiteral("http://127.0.0.1:9"));

    SessionStore store(data_dir.path());
    AttachmentManager attachments(&settings);

    Session s = store.create_session();
    s.title = QStringLiteral("两轮会话");
    llm::Message u1 = make_msg(QStringLiteral("user"), QStringLiteral("失败提问1"), QString());
    llm::Message a1 = make_msg(QStringLiteral("assistant"), QString(), QStringLiteral("error"));
    a1.errorCode = QStringLiteral("TIMEOUT");
    a1.errorMessage = QStringLiteral("请求超时");
    a1.errorRetryable = true;
    llm::Message u2 = make_msg(QStringLiteral("user"), QStringLiteral("成功提问2"), QString());
    llm::Message a2 = make_done_assistant(QStringLiteral("成功回答2正文"));
    a2.text = QStringLiteral("助手text字段快照");
    s.messages = {u1, a1, u2, a2};
    QVERIFY(store.save_session(s));

    ChatController controller(&settings, &store, &attachments);
    QSignalSpy status_spy(&controller, &ChatController::status_message);
    controller.switch_session(s.id);
    QCOMPARE(controller.current_session().messages.size(), 4);

    const auto snapshot2 = controller.current_session().messages.at(2);
    const auto snapshot3 = controller.current_session().messages.at(3);

    // 传提问1的助手下标（1）与兼容的用户下标（0）都应触发安全门拒绝
    controller.retry_message(1);
    controller.retry_message(0);
    // 越界下标同样不得引起修改或崩溃
    controller.retry_message(99);
    controller.retry_message(-1);

    QVERIFY(!controller.is_streaming());
    QVERIFY(status_spy.count() >= 2);
    const QString expected_tip = QStringLiteral("只能重试最后一轮提问，避免覆盖后续对话");
    QCOMPARE(qvariant_cast<QString>(status_spy.at(0).at(0)), expected_tip);
    QCOMPARE(qvariant_cast<QString>(status_spy.at(1).at(0)), expected_tip);

    const auto &after2 = controller.current_session().messages.at(2);
    const auto &after3 = controller.current_session().messages.at(3);
    QCOMPARE(after2.text, snapshot2.text);
    QCOMPARE(after2.status, snapshot2.status);
    QCOMPARE(after3.text, snapshot3.text);
    QCOMPARE(after3.status, snapshot3.status);
    QCOMPARE(after3.blocks.size(), snapshot3.blocks.size());
    QCOMPARE(after3.blocks.at(0).type, snapshot3.blocks.at(0).type);
    QCOMPARE(after3.blocks.at(0).text, snapshot3.blocks.at(0).text);
    QCOMPARE(after3.blocks.at(0).text, QStringLiteral("成功回答2正文"));
}

/**
 * @brief       验证末轮重试会清空本轮助手占位并重新发起请求，且保留历史轮
 * @return      none
 * @doxygen_sig_fp 92bc1d3216b5da1e
 */
void ChatControllerTest::retry_message_last_round_resends()
{
    QTemporaryDir data_dir;
    QVERIFY(data_dir.isValid());
    AppSettings settings;
    settings.set_data_dir(data_dir.path());
    settings.set_api_key(QStringLiteral("test-key"));
    // 指向本地未监听端口使其快速失败（连接拒绝）
    settings.set_base_url(QStringLiteral("http://127.0.0.1:9"));

    SessionStore store(data_dir.path());
    AttachmentManager attachments(&settings);

    Session s = store.create_session();
    s.title = QStringLiteral("末轮失败会话");
    llm::Message u1 = make_msg(QStringLiteral("user"), QStringLiteral("第一轮提问"), QString());
    llm::Message a1 = make_done_assistant(QStringLiteral("第一轮成功回答"));
    llm::Message u2 = make_msg(QStringLiteral("user"), QStringLiteral("第二轮提问"), QString());
    llm::Message a2 = make_msg(QStringLiteral("assistant"), QString(), QStringLiteral("error"));
    a2.errorCode = QStringLiteral("TIMEOUT");
    a2.errorRetryable = true;
    s.messages = {u1, a1, u2, a2};
    QVERIFY(store.save_session(s));

    ChatController controller(&settings, &store, &attachments);
    // 关闭适配器内部 15 秒级指数退避自动重试，让未监听端口的连接拒绝在毫秒级回调给控制层
    DeepSeekAdapter *adapter = controller.findChild<DeepSeekAdapter *>();
    QVERIFY(adapter != nullptr);
    adapter->retry_policy.maxRetries = 0;

    controller.switch_session(s.id);
    QCOMPARE(controller.current_session().messages.size(), 4);

    // 末轮助手消息下标为 3
    controller.retry_message(3);
    QVERIFY(controller.is_streaming());
    QCOMPARE(controller.current_session().messages.size(), 4);
    QCOMPARE(controller.current_session().messages.at(3).status, QStringLiteral("streaming"));
    QVERIFY(controller.current_session().messages.at(3).blocks.isEmpty());
    QVERIFY(!controller.current_session().messages.at(3).latestReminder.isEmpty());
    QCOMPARE(controller.current_session().messages.at(1).blocks.at(0).text, QStringLiteral("第一轮成功回答"));

    QTRY_VERIFY_WITH_TIMEOUT(!controller.is_streaming(), 5000);
    QCOMPARE(controller.current_session().messages.size(), 4);
    QCOMPARE(controller.current_session().messages.at(0).text, QStringLiteral("第一轮提问"));
    QCOMPARE(controller.current_session().messages.at(1).blocks.at(0).text, QStringLiteral("第一轮成功回答"));
    QCOMPARE(controller.current_session().messages.at(2).text, QStringLiteral("第二轮提问"));
    QCOMPARE(controller.current_session().messages.at(3).status, QStringLiteral("error"));
}

/**
 * @brief       验证会话 ID 安全校验、JSON 字段落盘与 list_sessions 文件名一致性检查
 * @return      none
 * @doxygen_sig_fp 88caecc03e192773
 */
void ChatControllerTest::session_store_sanitizes_ids_and_persists_reminder()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SessionStore store(dir.path());

    QVERIFY(SessionStore::check_safe_id(QStringLiteral("normal-id-123")));
    QVERIFY(!SessionStore::check_safe_id(QString()));
    QVERIFY(!SessionStore::check_safe_id(QStringLiteral(".")));
    QVERIFY(!SessionStore::check_safe_id(QStringLiteral("..")));
    QVERIFY(!SessionStore::check_safe_id(QStringLiteral("../evil")));
    QVERIFY(!SessionStore::check_safe_id(QStringLiteral("a/b")));
    QVERIFY(!SessionStore::check_safe_id(QStringLiteral("a\\b")));
    QVERIFY(!SessionStore::check_safe_id(QStringLiteral("a:b")));
    QVERIFY(!SessionStore::check_safe_id(QStringLiteral("a..b")));
    QVERIFY(!SessionStore::check_safe_id(QString(129, QLatin1Char('a'))));

    Session bad = store.create_session();
    bad.id = QStringLiteral("../evil");
    bad.messages.append(make_msg(QStringLiteral("user"), QStringLiteral("x"), QString()));
    QVERIFY(!store.save_session(bad));
    QVERIFY(!QFileInfo::exists(QDir(dir.path()).filePath(QStringLiteral("evil.json"))));
    Session out;
    QVERIFY(!store.load_session(QStringLiteral("../evil"), &out));
    QVERIFY(!store.delete_session(QStringLiteral("../evil")));

    Session s = store.create_session();
    s.id = QStringLiteral("persist-reminder");
    llm::Message m = make_done_assistant(QStringLiteral("带工具结果的回答"));
    m.latestReminder = QStringLiteral("<system-reminder>2026-12-28</system-reminder>");
    llm::MessageBlock raw_block;
    raw_block.type = QStringLiteral("web_fetch_tool_result");
    raw_block.resultSignature = QStringLiteral("sig-abc");
    raw_block.raw = QJsonObject{{QStringLiteral("type"), QStringLiteral("web_fetch_tool_result")},
                                {QStringLiteral("signature"), QStringLiteral("sig-abc")}};
    m.blocks.append(raw_block);
    s.messages.append(m);
    QVERIFY(store.save_session(s));

    Session loaded;
    QVERIFY(store.load_session(s.id, &loaded));
    QCOMPARE(loaded.messages.size(), 1);
    QCOMPARE(loaded.messages.at(0).latestReminder, m.latestReminder);
    QCOMPARE(loaded.messages.at(0).blocks.size(), 2);
    QCOMPARE(loaded.messages.at(0).blocks.at(1).raw.value(QStringLiteral("signature")).toString(),
             QStringLiteral("sig-abc"));

    // 文件名与内部 id 不一致的 JSON 在列表中被跳过
    const QString mismatch_path = QDir(store.sessions_dir()).filePath(QStringLiteral("file_name_id.json"));
    QFile f(mismatch_path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("id"), QStringLiteral("inner_other_id")}}).toJson());
    f.close();
    const auto metas = store.list_sessions();
    for (const SessionMeta &meta : metas)
        QVERIFY(meta.id != QStringLiteral("file_name_id"));
}

/**
 * @brief       验证删除会话清理附件时严格限制在附件根目录内
 * @return      none
 * @doxygen_sig_fp 6a8857179bbace6e
 */
void ChatControllerTest::delete_sessions_cleans_managed_attachments()
{
    QTemporaryDir data_dir;
    QVERIFY(data_dir.isValid());
    AppSettings settings;
    settings.set_data_dir(data_dir.path());
    settings.set_api_key(QStringLiteral("test-key"));
    settings.set_base_url(QStringLiteral("http://127.0.0.1:9"));

    SessionStore store(data_dir.path());
    AttachmentManager attachments(&settings);

    const QString managed_dir = QDir(data_dir.path()).filePath(QStringLiteral("attachments/att-clean-1"));
    const QString managed_file = QDir(managed_dir).filePath(QStringLiteral("pic.png"));
    const QString outside_file = QDir(data_dir.path()).filePath(QStringLiteral("outside/keep.txt"));
    QVERIFY(write_small_file(managed_file, QByteArray("PNG")));
    QVERIFY(write_small_file(outside_file, QByteArray("KEEP")));

    Session s = store.create_session();
    llm::Message u = make_msg(QStringLiteral("user"), QStringLiteral("带附件提问"), QString());
    llm::MessageAttachment a1;
    a1.id = QStringLiteral("att-clean-1");
    a1.name = QStringLiteral("pic.png");
    a1.localPath = managed_file;
    a1.serverId = QStringLiteral("file-api-clean-test");
    llm::MessageAttachment a2;
    a2.id = QStringLiteral("att-clean-2");
    a2.name = QStringLiteral("keep.txt");
    a2.localPath = outside_file;
    u.attachments = {a1, a2};
    s.messages.append(u);
    QVERIFY(store.save_session(s));

    ChatController controller(&settings, &store, &attachments);
    controller.delete_sessions(QStringList{s.id});

    QVERIFY(!QFileInfo::exists(managed_dir));
    QVERIFY(QFileInfo::exists(outside_file));
    Session gone;
    QVERIFY(!store.load_session(s.id, &gone));
}

/**
 * @brief       验证自定义 openai-completions 协议允许图片附件内联发送并拒绝非图片附件
 *
 * @return      none
 * @doxygen_sig_fp bfacac939ed20833
 */
void ChatControllerTest::custom_provider_images_inline()
{
    QTemporaryDir data_dir;
    QVERIFY(data_dir.isValid());
    AppSettings settings;
    settings.set_data_dir(data_dir.path());
    ModelProvider p;
    p.id = QStringLiteral("custom-cc");
    p.name = QStringLiteral("commond_code");
    p.protocol = QString::fromLatin1(protocol::kOpenAiCompletions);
    p.baseUrl = QStringLiteral("http://127.0.0.1:9");
    p.apiKey = QStringLiteral("test-key");
    p.custom = true;
    p.models = {QStringLiteral("deepseek/deepseek-v4-flash")};
    settings.set_providers({p});
    settings.set_selected_model(p.id, p.models.first());

    SessionStore store(data_dir.path());
    AttachmentManager attachments(&settings);
    attachments.set_inline_mode(true);

    Session s = store.create_session();
    QVERIFY(store.save_session(s));
    ChatController controller(&settings, &store, &attachments);
    DeepSeekAdapter *adapter = controller.findChild<DeepSeekAdapter *>();
    QVERIFY(adapter != nullptr);
    adapter->retry_policy.maxRetries = 0;
    controller.switch_session(s.id);

    // 内联模式下图片草稿直接就绪，不触发 DeepSeek 上传
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::blue);
    bool ok = false;
    QString error;
    const llm::MessageAttachment img = attachments.add_image(image, 0, &ok, &error);
    QVERIFY2(ok, qPrintable(error));
    QCOMPARE(img.uploadState, QStringLiteral("ready"));
    QVERIFY(!img.localPath.isEmpty());

    // 非图片附件在自定义协议下应被明确拒绝且不进入消息列表
    const QString doc_path = QDir(data_dir.path()).filePath(QStringLiteral("sample.txt"));
    QVERIFY(write_small_file(doc_path, QByteArray("hello")));
    QStringList add_errors;
    const QVector<llm::MessageAttachment> docs = attachments.add_files({doc_path}, 1, &add_errors);
    QCOMPARE(docs.size(), 1);
    QSignalSpy error_spy(&controller, &ChatController::error_status);
    controller.send_message(QStringLiteral("看文档"), docs, false, false);
    QVERIFY(!controller.is_streaming());
    QCOMPARE(error_spy.count(), 1);
    QVERIFY(qvariant_cast<QString>(error_spy.at(0).at(0)).contains(QStringLiteral("仅支持图片附件")));

    // 图片附件应放行并进入请求
    error_spy.clear();
    controller.send_message(QStringLiteral("看图"), {img}, false, false);
    QVERIFY2(error_spy.isEmpty(),
             error_spy.isEmpty() ? "" : qPrintable(qvariant_cast<QString>(error_spy.at(0).at(0))));
    QVERIFY(controller.is_streaming());
    const auto &msgs = controller.current_session().messages;
    QCOMPARE(msgs.size(), 2);
    QCOMPARE(msgs.at(0).attachments.size(), 1);
    QCOMPARE(msgs.at(0).attachments.at(0).localPath, img.localPath);

    QTRY_VERIFY_WITH_TIMEOUT(!controller.is_streaming(), 5000);
}

/**
 * @brief       验证删除 DeepSeek 账号后列表不再自动补回，且首次读取仍保留默认账号
 *
 * @return      none
 * @doxygen_sig_fp 638ef653e1958454
 */
void ChatControllerTest::deepseek_provider_delete_persists()
{
    // 未保存过提供商列表时仍应给出默认的 DeepSeek 账号，保证旧版升级与首次使用体验不变
    AppSettings settings;
    const QVector<ModelProvider> initial = settings.providers();
    QCOMPARE(initial.size(), 1);
    QCOMPARE(initial.first().id, QStringLiteral("deepseek"));

    // 模拟用户在模型页删除 DeepSeek 后仅剩自定义提供商并保存
    ModelProvider p;
    p.id = QStringLiteral("custom-cc");
    p.name = QStringLiteral("commond_code");
    p.protocol = QString::fromLatin1(protocol::kOpenAiCompletions);
    p.baseUrl = QStringLiteral("http://127.0.0.1:9");
    p.apiKey = QStringLiteral("test-key");
    p.custom = true;
    p.models = {QStringLiteral("deepseek/deepseek-v4-flash")};
    settings.set_providers({p});
    settings.sync();

    // 重新读取设置时不得因缺少 DeepSeek 而自动补回
    AppSettings reloaded;
    const QVector<ModelProvider> list = reloaded.providers();
    QCOMPARE(list.size(), 1);
    QCOMPARE(list.first().id, p.id);
    QVERIFY(reloaded.provider(QStringLiteral("deepseek")).id.isEmpty());
}

/**
 * @brief       运行聊天控制层测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 6f9defe5359fcf34
 */
int run_chat_controller_tests(int argc, char **argv)
{
    ChatControllerTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "chat_controller_test.moc"
