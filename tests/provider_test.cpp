/**
 * @file        provider_test.cpp
 * @brief       模型提供商测试：配置序列化、协议判断、环境变量回落、OpenAI 流转换与请求体组装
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
#include "llm/deepseek_adapter.h"
#include "llm/deepseek_translator.h"
#include "llm/openai_stream.h"
#include "model_provider.h"

#include <QtTest/QtTest>

class ProviderTest : public QObject {
    Q_OBJECT
private slots:
    void provider_json_round_trip();
    /**
     * @brief       测试各协议是否允许发送
     *
     * @return      none
     * @doxygen_sig_fp 026c7034a9827f9f
     */
    void sendable_protocols();
    /**
     * @brief       测试 API Key 缺省时回落到环境变量
     *
     * @return      none
     * @doxygen_sig_fp 62e77fd2c41d749f
     */
    void api_key_falls_back_to_environment();
    /**
     * @brief       测试 OpenAI 流式帧经转换器还原为内容块
     *
     * @return      none
     * @doxygen_sig_fp ed24dbe9f3eeba3e
     */
    void openai_frames_translate_to_blocks();
    /**
     * @brief       测试 Chat Completions 请求体将系统提示置于首条
     *
     * @return      none
     * @doxygen_sig_fp 406454e92bbd6219
     */
    void chat_completions_body_puts_system_first();
    /**
     * @brief       测试纯文本消息过滤思考块与 latest_reminder
     *
     * @return      none
     * @doxygen_sig_fp ea654501f1dc779d
     */
    void plain_messages_skip_thinking_and_reminder();
    /**
     * @brief       测试仅 commandcode.ai 主机携带会话头
     *
     * @return      none
     * @doxygen_sig_fp b8d10e7209f01483
     */
    void gateway_session_header_only_for_commandcode();
};

/**
 * @brief       提供商配置经 JSON 往返后字段保持一致，重复模型被去重
 * @return      none
 * @doxygen_sig_fp 27fa8666fc524910
 */
void ProviderTest::provider_json_round_trip()
{
    ModelProvider p;
    p.id = QStringLiteral("custom-1");
    p.name = QStringLiteral("Magpie · OpenAI");
    p.protocol = QString::fromLatin1(protocol::kOpenAiCompletions);
    p.baseUrl = QStringLiteral("https://example.com/v1");
    p.apiKey = QStringLiteral("sk-test");
    p.envKey = QStringLiteral("EXAMPLE_API_KEY");
    p.custom = true;
    p.models = {QStringLiteral("m1"), QStringLiteral("m2")};

    const ModelProvider q = provider_from_json(provider_to_json(p));
    QCOMPARE(q.id, p.id);
    QCOMPARE(q.name, p.name);
    QCOMPARE(q.protocol, p.protocol);
    QCOMPARE(q.baseUrl, p.baseUrl);
    QCOMPARE(q.apiKey, p.apiKey);
    QCOMPARE(q.envKey, p.envKey);
    QVERIFY(q.custom);
    QCOMPARE(q.models, p.models);

    QJsonObject raw = provider_to_json(p);
    raw.insert(QStringLiteral("models"), QJsonArray{QStringLiteral("m1"), QStringLiteral("m1"), QString()});
    QCOMPARE(provider_from_json(raw).models, QStringList{QStringLiteral("m1")});
}

/**
 * @brief       仅 DeepSeek、Messages 与 Chat Completions 协议可以发送，其余仅可配置
 * @return      none
 * @doxygen_sig_fp 1f19a62a50b85b1b
 */
void ProviderTest::sendable_protocols()
{
    QVERIFY(protocol::is_sendable(QString::fromLatin1(protocol::kDeepSeek)));
    QVERIFY(protocol::is_sendable(QString::fromLatin1(protocol::kAnthropicMessages)));
    QVERIFY(protocol::is_sendable(QString::fromLatin1(protocol::kOpenAiCompletions)));
    QVERIFY(!protocol::is_sendable(QString::fromLatin1(protocol::kOpenAiResponses)));
    QVERIFY(!protocol::is_sendable(QString::fromLatin1(protocol::kGoogleGenerativeAi)));
    QVERIFY(!protocol::is_sendable(QString::fromLatin1(protocol::kOther)));
}

/**
 * @brief       界面未填写 Key 时读取内置目录的环境变量，界面填写的值优先
 * @return      none
 * @doxygen_sig_fp 695ebf3a043c62c4
 */
void ProviderTest::api_key_falls_back_to_environment()
{
    const QByteArray name = "AI_CHAT_PROVIDER_TEST_KEY";
    qputenv(name.constData(), "env-key");

    ModelProvider p;
    p.envKey = QString::fromLatin1(name);
    QCOMPARE(effective_api_key(p), QStringLiteral("env-key"));

    p.apiKey = QStringLiteral("typed-key");
    QCOMPARE(effective_api_key(p), QStringLiteral("typed-key"));
    qunsetenv(name.constData());
}

/**
 * @brief       OpenAI 流式帧经转换器后，可由 DeepSeekTranslator 还原为思考块与正文块，并得到停止原因
 * @return      none
 * @doxygen_sig_fp d12befb4ec307d32
 */
void ProviderTest::openai_frames_translate_to_blocks()
{
    const QStringList frames = {
        QStringLiteral(R"({"id":"c1","choices":[{"delta":{"reasoning_content":"想一想"}}]})"),
        QStringLiteral(R"({"choices":[{"delta":{"content":"你好"}}]})"),
        QStringLiteral(R"({"choices":[{"delta":{"content":"！"},"finish_reason":"stop"}]})"),
        QStringLiteral(R"({"choices":[],"usage":{"prompt_tokens":38,"completion_tokens":15,"total_tokens":53,"prompt_tokens_details":{"cached_tokens":8}}})"),
        QStringLiteral("[DONE]"),
    };

    OpenAiStreamConverter converter;
    DeepSeekTranslator translator;
    for (const QString &frame : frames) {
        SseParser::Event ev;
        ev.type = QStringLiteral("message");
        ev.data = frame;
        for (const SseParser::Event &converted : converter.convert(ev)) {
            bool ok = true;
            QString err;
            translator.process_event(converted.type, converted.data, &ok, &err);
            QVERIFY2(ok, qPrintable(err));
        }
    }

    const QVector<llm::MessageBlock> blocks = translator.completed_blocks();
    QCOMPARE(blocks.size(), 2);
    QCOMPARE(blocks.at(0).type, QStringLiteral("thinking"));
    QCOMPARE(blocks.at(0).text, QStringLiteral("想一想"));
    QCOMPARE(blocks.at(1).type, QStringLiteral("text"));
    QCOMPARE(blocks.at(1).text, QStringLiteral("你好！"));
    QCOMPARE(translator.stop_reason(), QStringLiteral("end_turn"));
    // prompt_tokens 含缓存命中，折算后 input_tokens 不含缓存读取
    QCOMPARE(translator.usage().inputTokens, qint64(30));
    QCOMPARE(translator.usage().cacheReadTokens, qint64(8));
    QCOMPARE(translator.usage().outputTokens, qint64(15));
}

/**
 * @brief       Chat Completions 请求体：系统提示位于首条，启用流式，未设置时不发送 max_tokens
 * @return      none
 * @doxygen_sig_fp 98fe32c42a0e9358
 */
void ProviderTest::chat_completions_body_puts_system_first()
{
    llm::ChatRequest request;
    request.model = QStringLiteral("gpt-test");
    request.system = QStringLiteral("系统提示");
    llm::Message user;
    user.role = QStringLiteral("user");
    user.text = QStringLiteral("你好");
    request.messages = DeepSeekAdapter::build_plain_messages({}, user);

    const QJsonObject body = DeepSeekAdapter::build_chat_completions_body(request);
    const QJsonArray messages = body.value(QStringLiteral("messages")).toArray();
    QCOMPARE(messages.size(), 2);
    QCOMPARE(messages.first().toObject().value(QStringLiteral("role")).toString(), QStringLiteral("system"));
    QCOMPARE(messages.last().toObject().value(QStringLiteral("content")).toString(), QStringLiteral("你好"));
    QVERIFY(body.value(QStringLiteral("stream")).toBool());
    QVERIFY(!body.contains(QStringLiteral("max_tokens")));
}

/**
 * @brief       纯文本消息只保留用户文本与助手正文，思考块与 latest_reminder 不回放
 * @return      none
 * @doxygen_sig_fp ccb359f7c7c992a2
 */
void ProviderTest::plain_messages_skip_thinking_and_reminder()
{
    llm::Message q1;
    q1.role = QStringLiteral("user");
    q1.text = QStringLiteral("q1");
    q1.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    llm::MessageBlock thinking;
    thinking.type = QStringLiteral("thinking");
    thinking.text = QStringLiteral("内部推理");
    llm::MessageBlock text;
    text.type = QStringLiteral("text");
    text.text = QStringLiteral("a1");
    llm::Message a1;
    a1.role = QStringLiteral("assistant");
    a1.status = QStringLiteral("done");
    a1.stopReason = QStringLiteral("end_turn");
    a1.blocks = {thinking, text};
    llm::Message q2;
    q2.role = QStringLiteral("user");
    q2.text = QStringLiteral("q2");

    const QJsonArray messages = DeepSeekAdapter::build_plain_messages({q1, a1}, q2);
    QCOMPARE(messages.size(), 3);
    QCOMPARE(messages.at(1).toObject().value(QStringLiteral("content")).toString(), QStringLiteral("a1"));
    QCOMPARE(messages.at(2).toObject().value(QStringLiteral("content")).toString(), QStringLiteral("q2"));
    for (const QJsonValue &v : messages)
        QVERIFY(v.toObject().value(QStringLiteral("role")).toString() != QLatin1String("latest_reminder"));
}

/**
 * @brief       CommandCode-Session-Id 只发送给 commandcode.ai 且有会话 ID 时，其他主机与域名后缀相似的主机都不带该头
 * @return      none
 * @doxygen_sig_fp c9ed587b6e8be084
 */
void ProviderTest::gateway_session_header_only_for_commandcode()
{
    llm::ChatRequest request;
    request.sessionId = QStringLiteral("conv-1");

    request.baseUrl = QStringLiteral("https://api.commandcode.ai/provider/v1");
    QNetworkRequest command_code(QUrl(request.baseUrl + QStringLiteral("/messages")));
    DeepSeekAdapter::apply_gateway_headers(&command_code, request);
    QCOMPARE(command_code.rawHeader("CommandCode-Session-Id"), QByteArray("conv-1"));

    request.baseUrl = QStringLiteral("https://api.openai.com/v1");
    QNetworkRequest openai(QUrl(request.baseUrl + QStringLiteral("/chat/completions")));
    DeepSeekAdapter::apply_gateway_headers(&openai, request);
    QVERIFY(!openai.hasRawHeader("CommandCode-Session-Id"));

    request.baseUrl = QStringLiteral("https://notcommandcode.ai/v1");
    QNetworkRequest lookalike(QUrl(request.baseUrl + QStringLiteral("/messages")));
    DeepSeekAdapter::apply_gateway_headers(&lookalike, request);
    QVERIFY(!lookalike.hasRawHeader("CommandCode-Session-Id"));

    request.baseUrl = QStringLiteral("https://api.commandcode.ai/provider/v1");
    request.sessionId.clear();
    QNetworkRequest no_session(QUrl(request.baseUrl + QStringLiteral("/messages")));
    DeepSeekAdapter::apply_gateway_headers(&no_session, request);
    QVERIFY(!no_session.hasRawHeader("CommandCode-Session-Id"));
}

/**
 * @brief       运行模型提供商测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 374f4a9adb4defd7
 */
int run_provider_tests(int argc, char **argv)
{
    ProviderTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "provider_test.moc"
