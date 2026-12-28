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

#include <QHostAddress>
#include <QPointer>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest/QtTest>

namespace {

/**
 * @brief       构造 HTTP/1.1 SSE 分块响应头
 *
 * @return      响应头字节
 * @doxygen_sig_fp 7f5fe7d0d103037d
 */
QByteArray sse_http_header()
{
    return QByteArrayLiteral("HTTP/1.1 200 OK\r\n"
                             "Content-Type: text/event-stream\r\n"
                             "Transfer-Encoding: chunked\r\n"
                             "Connection: close\r\n"
                             "\r\n");
}

/**
 * @brief       把一段 SSE 字节编码为 HTTP chunked 块
 *
 * @param[in]   {payload} const QByteArray& 响应分块正文
 * @return      chunked 编码字节
 * @doxygen_sig_fp 58c5c4a1d6fe8960
 */
QByteArray encode_http_chunk(const QByteArray &payload)
{
    return QByteArray::number(payload.size(), 16) + "\r\n" + payload + "\r\n";
}

/// 仅监听本机回环的测试 SSE 服务器：收齐一个 POST 后按配置发送响应并可选保持连接
struct LocalSseServer {
    QTcpServer server;
    QByteArray response_body;
    bool keep_open = false;
    int request_count = 0;
    QVector<QPointer<QTcpSocket>> sockets;

    /**
     * @brief       启动本地回环测试服务器并配置响应内容
     *
     * @param[in]   {body} const QByteArray& 响应体字节
     * @param[in]   {keep} bool 是否保持连接不关闭
     * @return      监听成功返回 true
     * @doxygen_sig_fp 3c71dbb1929bfa8d
     */
    bool start(const QByteArray &body, bool keep)
    {
        response_body = body;
        keep_open = keep;
        if (!server.listen(QHostAddress::LocalHost, 0))
            return false;
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this]() {
            while (server.hasPendingConnections()) {
                QTcpSocket *socket = server.nextPendingConnection();
                sockets.append(socket);
                QObject::connect(socket, &QTcpSocket::readyRead, socket,
                                 [this, socket, req_buf = QByteArray(), responded = false]() mutable {
                    req_buf.append(socket->readAll());
                    if (responded)
                        return;
                    const int header_end = req_buf.indexOf("\r\n\r\n");
                    if (header_end < 0)
                        return;
                    int content_length = 0;
                    const QList<QByteArray> lines = req_buf.left(header_end).split('\n');
                    for (const QByteArray &line : lines) {
                        const QByteArray t = line.trimmed();
                        if (t.toLower().startsWith("content-length:"))
                            content_length = t.mid(15).trimmed().toInt();
                    }
                    if (req_buf.size() < header_end + 4 + content_length)
                        return;
                    // 每个 HTTP 请求只回一次响应，后续到达的字节直接忽略
                    responded = true;
                    ++request_count;
                    QByteArray wire = sse_http_header();
                    if (!response_body.isEmpty())
                        wire += encode_http_chunk(response_body);
                    if (!keep_open)
                        wire += "0\r\n\r\n";
                    socket->write(wire);
                    socket->flush();
                    if (!keep_open)
                        socket->disconnectFromHost();
                });
            }
        });
        return true;
    }

    /**
     * @brief       返回本地测试服务器根地址
     *
     * @return      形如 http://127.0.0.1:port 的地址
     * @doxygen_sig_fp a8b398611e93a97c
     */
    QString base_url() const
    {
        return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort());
    }

    /**
     * @brief       关闭所有已接受的测试连接
     *
     * @return      none
     * @doxygen_sig_fp 66f174f022966c0d
     */
    void close_sockets()
    {
        for (const QPointer<QTcpSocket> &s : sockets) {
            if (s)
                s->close();
        }
    }
};

/**
 * @brief       构造指向本地测试服务器的聊天请求
 *
 * @param[in]   {baseUrl} const QString& 本地服务根地址
 * @param[in]   {protocol_name} const char* 协议常量
 * @return      聊天请求参数
 * @doxygen_sig_fp 16c4cca39221c4df
 */
llm::ChatRequest make_local_request(const QString &baseUrl, const char *protocol_name)
{
    llm::ChatRequest req;
    req.baseUrl = baseUrl;
    req.protocol = QString::fromLatin1(protocol_name);
    req.apiKey = QStringLiteral("sk-test");
    req.model = QStringLiteral("test-model");
    llm::Message user;
    user.role = QStringLiteral("user");
    user.text = QStringLiteral("你好");
    req.messages = DeepSeekAdapter::build_plain_messages({}, user);
    return req;
}

} // namespace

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
    /**
     * @brief       测试 message_stop 未断 TCP 时立即成功收尾
     *
     * @return      none
     * @doxygen_sig_fp f790476a4827f612
     */
    void deepseek_message_stop_finishes_before_socket_close();
    /**
     * @brief       测试 OpenAI 无 DONE 关流时成功并保留 usage
     *
     * @return      none
     * @doxygen_sig_fp a24b8de829c6d152
     */
    void openai_finish_without_done_succeeds();
    /**
     * @brief       测试 OpenAI 无 finish_reason 的 DONE 判为断流
     *
     * @return      none
     * @doxygen_sig_fp 716411a58908c234
     */
    void openai_done_without_finish_reason_fails();
    /**
     * @brief       测试无名流内错误帧判 InvalidRequest 不重试
     *
     * @return      none
     * @doxygen_sig_fp a52be18885801a51
     */
    void unnamed_stream_error_is_handled_without_retry();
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
 * @brief       测试服务端保持长连接时 message_stop 立即完成请求，后续坏帧不再生效
 *
 * @return      none
 * @doxygen_sig_fp e2cb41a16c934b98
 */
void ProviderTest::deepseek_message_stop_finishes_before_socket_close()
{
    const QByteArray sse =
        "event: message_start\ndata: {\"type\":\"message_start\",\"message\":{\"id\":\"m1\",\"type\":\"message\",\"role\":\"assistant\",\"usage\":{\"input_tokens\":5,\"output_tokens\":0}}}\n\n"
        "event: content_block_start\ndata: {\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"text\",\"text\":\"\"}}\n\n"
        "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"你好\"}}\n\n"
        "event: content_block_stop\ndata: {\"type\":\"content_block_stop\",\"index\":0}\n\n"
        "event: message_delta\ndata: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"end_turn\"},\"usage\":{\"output_tokens\":4}}\n\n"
        "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n"
        "data: {broken json\n\n";

    LocalSseServer srv;
    QVERIFY2(srv.start(sse, true), "本地回环端口监听失败");
    DeepSeekAdapter adapter;
    adapter.retry_policy.maxRetries = 0;
    QSignalSpy finished_spy(&adapter, &LlmAdapter::request_finished);
    QSignalSpy failed_spy(&adapter, &LlmAdapter::request_failed);

    adapter.send_request(make_local_request(srv.base_url(), protocol::kDeepSeek));
    QTRY_VERIFY_WITH_TIMEOUT(finished_spy.size() == 1, 2000);
    QCOMPARE(failed_spy.size(), 0);
    QVERIFY(!adapter.is_busy());

    const QVector<llm::MessageBlock> blocks =
        finished_spy.at(0).at(0).value<QVector<llm::MessageBlock>>();
    QCOMPARE(blocks.size(), 1);
    QCOMPARE(blocks.at(0).text, QStringLiteral("你好"));

    // 随后关闭服务端 socket，已完成的请求不得再发任何 finished/failed 信号
    srv.close_sockets();
    QTest::qWait(150);
    QCOMPARE(finished_spy.size(), 1);
    QCOMPARE(failed_spy.size(), 0);
    QCOMPARE(srv.request_count, 1);
}

/**
 * @brief       测试 OpenAI 流无 [DONE] 直接 EOF 时凭 finish_reason 与 EOF 兜底成功
 *
 * @return      none
 * @doxygen_sig_fp 4789bcdd56f5aabf
 */
void ProviderTest::openai_finish_without_done_succeeds()
{
    const QByteArray sse =
        "data: {\"id\":\"c1\",\"choices\":[{\"delta\":{\"content\":\"OK\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}\n\n"
        "data: {\"choices\":[],\"usage\":{\"prompt_tokens\":11,\"completion_tokens\":6,\"total_tokens\":17}}\n\n";

    LocalSseServer srv;
    QVERIFY2(srv.start(sse, false), "本地回环端口监听失败");
    DeepSeekAdapter adapter;
    adapter.retry_policy.maxRetries = 0;
    QSignalSpy finished_spy(&adapter, &LlmAdapter::request_finished);
    QSignalSpy failed_spy(&adapter, &LlmAdapter::request_failed);

    adapter.send_request(make_local_request(srv.base_url(), protocol::kOpenAiCompletions));
    QTRY_VERIFY_WITH_TIMEOUT(finished_spy.size() == 1, 2000);
    QCOMPARE(failed_spy.size(), 0);

    const llm::Usage usage = finished_spy.at(0).at(2).value<llm::Usage>();
    QCOMPARE(usage.inputTokens, qint64(11));
    QCOMPARE(usage.outputTokens, qint64(6));
    QCOMPARE(finished_spy.at(0).at(1).toString(), QStringLiteral("end_turn"));
    srv.close_sockets();
}

/**
 * @brief       测试 OpenAI 流只有 [DONE] 没有 finish_reason 时判为 StreamClosed
 *
 * @return      none
 * @doxygen_sig_fp 179f16c4382aaaac
 */
void ProviderTest::openai_done_without_finish_reason_fails()
{
    const QByteArray sse =
        "data: {\"id\":\"c1\",\"choices\":[{\"delta\":{\"content\":\"hi\"}}]}\n\n"
        "data: [DONE]\n\n";

    LocalSseServer srv;
    QVERIFY2(srv.start(sse, false), "本地回环端口监听失败");
    DeepSeekAdapter adapter;
    adapter.retry_policy.maxRetries = 0;
    QSignalSpy finished_spy(&adapter, &LlmAdapter::request_finished);
    QSignalSpy failed_spy(&adapter, &LlmAdapter::request_failed);

    adapter.send_request(make_local_request(srv.base_url(), protocol::kOpenAiCompletions));
    QTRY_VERIFY_WITH_TIMEOUT(failed_spy.size() == 1, 2000);
    QCOMPARE(finished_spy.size(), 0);
    const llm::LlmError err = failed_spy.at(0).at(0).value<llm::LlmError>();
    QCOMPARE(err.code, llm::LlmErrorCode::StreamClosed);
    srv.close_sockets();
}

/**
 * @brief       测试不带 event: 行的流内错误帧被识别为不可重试 InvalidRequest
 *
 * @return      none
 * @doxygen_sig_fp 8b89caaeeded37b9
 */
void ProviderTest::unnamed_stream_error_is_handled_without_retry()
{
    const QByteArray sse =
        "data: {\"type\":\"error\",\"error\":{\"type\":\"invalid_request_error\",\"message\":\"bad param\"}}\n\n";

    LocalSseServer srv;
    QVERIFY2(srv.start(sse, true), "本地回环端口监听失败");
    DeepSeekAdapter adapter;
    adapter.retry_policy.maxRetries = 0;
    QSignalSpy finished_spy(&adapter, &LlmAdapter::request_finished);
    QSignalSpy failed_spy(&adapter, &LlmAdapter::request_failed);

    adapter.send_request(make_local_request(srv.base_url(), protocol::kDeepSeek));
    QTRY_VERIFY_WITH_TIMEOUT(failed_spy.size() == 1, 2000);
    QCOMPARE(finished_spy.size(), 0);
    const llm::LlmError err = failed_spy.at(0).at(0).value<llm::LlmError>();
    QCOMPARE(err.code, llm::LlmErrorCode::InvalidRequest);
    QVERIFY(!adapter.is_busy());

    srv.close_sockets();
    QTest::qWait(150);
    QCOMPARE(failed_spy.size(), 1);
    QCOMPARE(finished_spy.size(), 0);
    QCOMPARE(srv.request_count, 1); // 验证服务端只收到 1 次 POST，未发生自动重试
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
