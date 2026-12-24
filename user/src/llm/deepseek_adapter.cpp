/**
 * @file        deepseek_adapter.cpp
 * @brief       DeepSeek 适配器实现：请求体组装、SSE 处理、空闲超时与重试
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

#include "model_provider.h"

#include "app_info.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUrl>

namespace {

const int kIdleTimeoutMs = 300 * 1000;

/**
 * @brief       判断附件是否可用于请求
 *
 * @param[in]   {a} const llm::MessageAttachment& 消息附件
 * @return      操作是否成功
 * @doxygen_sig_fp af2598442a5f5c8b
 */
bool attachment_usable(const llm::MessageAttachment &a)
{
    return !a.serverId.trimmed().isEmpty();
}

/**
 * @brief       判断用户消息是否有可发送内容
 *
 * @param[in]   {m} const llm::Message& 消息对象
 * @return      操作是否成功
 * @doxygen_sig_fp 1bde4d2b244bca13
 */
bool user_message_has_content(const llm::Message &m)
{
    if (!m.text.isEmpty())
        return true;
    for (const auto &a : m.attachments) {
        if (attachment_usable(a))
            return true;
    }
    return false;
}

/**
 * @brief       判断消息是否包含非空文本
 *
 * @param[in]   {m} const llm::Message& 消息对象
 * @return      判断结果
 * @doxygen_sig_fp 8d3e15da53d13928
 */
bool has_nonempty_text(const llm::Message &m)
{
    for (const auto &b : m.blocks) {
        if (b.type == QLatin1String("text") && !b.text.trimmed().isEmpty())
            return true;
    }
    return false;
}

/**
 * @brief       查找配对的 read_link 结果块
 *
 * @param[in]   {blocks} const QVector<llm::MessageBlock>& 消息内容块列表
 * @param[in]   {tool_use_id} const QString& 工具调用 ID
 * @param[out]  {result_out} llm::MessageBlock* 匹配结果输出
 * @return      操作是否成功
 * @doxygen_sig_fp e465ee0d8a451e26
 */
bool find_read_link_result(const QVector<llm::MessageBlock> &blocks, const QString &tool_use_id,
                           llm::MessageBlock *result_out)
{
    for (const auto &b : blocks) {
        if (b.type != QLatin1String("web_fetch_tool_result"))
            continue;
        if (!tool_use_id.isEmpty() && b.toolUseId != tool_use_id)
            continue;
        if (b.isError)
            continue;
        if (b.resultSignature.trimmed().isEmpty())
            continue;
        if (result_out)
            *result_out = b;
        return true;
    }
    return false;
}

} // namespace

/**
 * @brief       构造 DeepSeek 适配器
 *
 * @param[in]   {parent} QObject* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 5703d7ae5595fb9a
 */
DeepSeekAdapter::DeepSeekAdapter(QObject *parent)
    : LlmAdapter(parent)
{
    m_nam = new QNetworkAccessManager(this);
    m_idle_timer.setSingleShot(true);
    m_idle_timer.setInterval(kIdleTimeoutMs);
    connect(&m_idle_timer, &QTimer::timeout, this, &DeepSeekAdapter::on_idle_timeout);

    m_retry_timer.setSingleShot(true);
    connect(&m_retry_timer, &QTimer::timeout, this, &DeepSeekAdapter::on_retry_timeout);
}

/**
 * @brief       析构 DeepSeekAdapter 对象
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp ae55996402d965d7
 */
DeepSeekAdapter::~DeepSeekAdapter()
{
    reset_reply();
}

/**
 * @brief       规范化 API 根地址（去尾部斜杠）
 *
 * @param[in]   {baseUrl} const QString& API 根地址
 * @return      字符串结果
 * @doxygen_sig_fp f5a4ade1899635af
 */
QString DeepSeekAdapter::normalize_base_url(const QString &baseUrl)
{
    QString b = baseUrl.trimmed();
    if (b.isEmpty())
        b = QString::fromLatin1(APP_DEFAULT_BASE_URL);
    while (b.endsWith(QLatin1Char('/')))
        b.chop(1);
    return b;
}

/**
 * @brief       返回默认系统提示词
 *
 * @return      字符串结果
 * @doxygen_sig_fp 96cd8548775c81e4
 */
QString DeepSeekAdapter::default_system_prompt()
{
    return QStringLiteral("该助手为DeepSeek，由深度求索公司创造。");
}

/**
 * @brief       生成 latest_reminder 文本
 *
 * @param[in]   {date} const QDate& 日期
 * @return      字符串结果
 * @doxygen_sig_fp 5e9b8a4099f2166d
 */
QString DeepSeekAdapter::latest_reminder_text(const QDate &date)
{
    static const char *weekdays[] = {"", "一", "二", "三", "四", "五", "六", "日"};
    const int dow = date.dayOfWeek();
    const QString weekday = QStringLiteral("星期") + QString::fromUtf8(weekdays[qBound(1, dow, 7)]);
    return QStringLiteral("%1年%2月%3日,%4,Web,简体中文")
        .arg(date.year())
        .arg(date.month())
        .arg(date.day())
        .arg(weekday);
}

/**
 * @brief       构造带鉴权与版本头的网络请求
 *
 * @param[in]   {url} const QString& 请求地址
 * @param[in]   {apiKey} const QString& API Key
 * @param[in]   {beta} bool 是否附加 files beta 头
 * @param[in]   {eventStream} bool 是否期望 SSE 流
 * @return      构造好的网络请求
 * @doxygen_sig_fp 0908ef5ce2402d17
 */
QNetworkRequest DeepSeekAdapter::make_api_request(const QString &url, const QString &apiKey, bool beta,
                                                  bool eventStream)
{
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("x-api-key", apiKey.toUtf8());
    req.setRawHeader("anthropic-version", "2023-06-01");
    req.setRawHeader("content-type", "application/json");
    req.setRawHeader("accept", eventStream ? "text/event-stream" : "application/json");
    req.setRawHeader("user-agent", QByteArray("ai_chat/") + APP_VERSION);
    if (beta)
        req.setRawHeader("anthropic-beta", "files-api-2025-04-14");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    return req;
}

/**
 * @brief       为 commandcode.ai 网关附加 CommandCode-Session-Id 头（其他主机不发送）
 *
 * @param[in,out] {req} QNetworkRequest* 待补充头的网络请求
 * @param[in]   {request} const llm::ChatRequest& 请求参数，使用其中的 baseUrl 与 sessionId
 * @return      none
 * @doxygen_sig_fp e6f769a9dc11a164
 */
void DeepSeekAdapter::apply_gateway_headers(QNetworkRequest *req, const llm::ChatRequest &request)
{
    const QString host = QUrl(request.baseUrl).host();
    const bool command_code = host == QLatin1String("commandcode.ai") || host.endsWith(QLatin1String(".commandcode.ai"));
    if (command_code && !request.sessionId.isEmpty())
        req->setRawHeader("CommandCode-Session-Id", request.sessionId.toUtf8());
}

/**
 * @brief       构建用户消息 JSON
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @param[in]   {reminder} const QString& latest_reminder 文本
 * @return      JSON 对象
 * @doxygen_sig_fp 8996a7c1f5e9f0a9
 */
QJsonObject DeepSeekAdapter::build_user_message(const llm::Message &message, const QString &reminder)
{
    Q_UNUSED(reminder);
    QJsonObject obj;
    obj.insert(QStringLiteral("role"), QStringLiteral("user"));

    QJsonArray blocks;
    for (const auto &a : message.attachments) {
        if (!attachment_usable(a))
            continue;
        QJsonObject source;
        source.insert(QStringLiteral("type"), QStringLiteral("file"));
        source.insert(QStringLiteral("file_id"), a.serverId);
        QJsonObject block;
        block.insert(QStringLiteral("type"), a.isImage ? QStringLiteral("image") : QStringLiteral("document"));
        block.insert(QStringLiteral("source"), source);
        blocks.append(block);
    }
    // 无文件块时按纯文本字符串回放（与 chat-demo 的 toUserParam 一致）；
    // 有文件块时才使用内容块数组，且文件块在前、文本块在后。
    if (blocks.isEmpty()) {
        obj.insert(QStringLiteral("content"), message.text);
        return obj;
    }
    if (!message.text.isEmpty()) {
        QJsonObject tb;
        tb.insert(QStringLiteral("type"), QStringLiteral("text"));
        tb.insert(QStringLiteral("text"), message.text);
        blocks.append(tb);
    }
    obj.insert(QStringLiteral("content"), blocks);
    return obj;
}

/**
 * @brief       构建历史助手消息内容块
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      JSON 数组
 * @doxygen_sig_fp bb72aab33e158aa9
 */
QJsonArray DeepSeekAdapter::build_assistant_content(const llm::Message &message)
{
    QJsonArray content;
    QString pending_text;
    bool need_separator = false;

    auto flush_text = [&]() {
        if (!pending_text.isEmpty()) {
            QJsonObject tb;
            tb.insert(QStringLiteral("type"), QStringLiteral("text"));
            tb.insert(QStringLiteral("text"), pending_text);
            content.append(tb);
            pending_text.clear();
        }
        need_separator = false;
    };

    const QVector<llm::MessageBlock> &blocks = message.blocks;
    for (int i = 0; i < blocks.size(); ++i) {
        const llm::MessageBlock &b = blocks.at(i);
        if (b.type == QLatin1String("text")) {
            if (!pending_text.isEmpty() && need_separator)
                pending_text += QStringLiteral("\n\n");
            pending_text += b.text;
            need_separator = false;
        } else if (b.type == QLatin1String("thinking")) {
            // 历史轮次不回传思考块及其签名，仅作为文本分隔
            if (!pending_text.isEmpty())
                need_separator = true;
        } else if (b.type == QLatin1String("server_tool_use")) {
            if (b.kind != QLatin1String("read_link"))
                continue; // 搜索类工具块不回传
            llm::MessageBlock result_block;
            if (!find_read_link_result(blocks, b.id, &result_block)) {
                // 缺少有效签名或结果失败：调用与结果都不回传
                if (!pending_text.isEmpty())
                    need_separator = true;
                continue;
            }
            flush_text();

            QJsonObject use;
            use.insert(QStringLiteral("type"), QStringLiteral("server_tool_use"));
            use.insert(QStringLiteral("id"), b.id);
            use.insert(QStringLiteral("name"), b.name);
            use.insert(QStringLiteral("input"), b.input);
            if (!b.kind.isEmpty())
                use.insert(QStringLiteral("kind"), b.kind);
            content.append(use);

            QJsonObject raw = result_block.raw.isEmpty()
                ? QJsonObject()
                : result_block.raw;
            if (raw.isEmpty()) {
                QJsonObject fetch_content;
                fetch_content.insert(QStringLiteral("type"), QStringLiteral("web_fetch_result"));
                fetch_content.insert(QStringLiteral("url"), result_block.fetch.url);
                QJsonObject inner;
                inner.insert(QStringLiteral("title"), result_block.fetch.title);
                inner.insert(QStringLiteral("text"), result_block.fetch.text);
                fetch_content.insert(QStringLiteral("content"), inner);
                fetch_content.insert(QStringLiteral("published_at"), result_block.fetch.publishedAt);
                fetch_content.insert(QStringLiteral("signature"), result_block.resultSignature);
                raw.insert(QStringLiteral("type"), QStringLiteral("web_fetch_tool_result"));
                raw.insert(QStringLiteral("tool_use_id"), result_block.toolUseId.isEmpty() ? b.id
                                                                                           : result_block.toolUseId);
                raw.insert(QStringLiteral("content"), fetch_content);
            } else {
                if (!raw.contains(QStringLiteral("type")))
                    raw.insert(QStringLiteral("type"), QStringLiteral("web_fetch_tool_result"));
                if (!raw.contains(QStringLiteral("tool_use_id")))
                    raw.insert(QStringLiteral("tool_use_id"),
                               result_block.toolUseId.isEmpty() ? b.id : result_block.toolUseId);
                // 若解析出的签名不在 raw 顶层，则补充一个顶层 signature 以便回放
                if (!raw.contains(QStringLiteral("signature"))
                    && !result_block.resultSignature.isEmpty())
                    raw.insert(QStringLiteral("signature"), result_block.resultSignature);
            }
            content.append(raw);
        } else if (b.type == QLatin1String("web_fetch_tool_result")) {
            // 只在配对 server_tool_use 时回传
            continue;
        } else {
            // 搜索类结果等不回传；其后的文本以空行分隔
            if (!pending_text.isEmpty())
                need_separator = true;
        }
    }
    flush_text();
    return content;
}

/**
 * @brief       判断助手消息是否可用于上下文回放
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      操作是否成功
 * @doxygen_sig_fp f50c40d73c65816e
 */
bool DeepSeekAdapter::assistant_message_usable(const llm::Message &message)
{
    if (message.role != QLatin1String("assistant"))
        return false;
    if (message.status != QLatin1String("done") && message.status != QLatin1String("stopped"))
        return false;
    if (message.stopReason == QLatin1String("refusal") || message.status == QLatin1String("refusal"))
        return false;
    return has_nonempty_text(message);
}

/**
 * @brief       构建请求 messages 数组
 *
 * @param[in]   {history} const QVector<llm::Message>& 历史消息列表
 * @param[in]   {current} const llm::Message& 当前消息或列表项
 * @param[in]   {date} const QDate& 日期
 * @return      JSON 数组
 * @doxygen_sig_fp 5357096bcca8d871
 */
QJsonArray DeepSeekAdapter::build_messages(const QVector<llm::Message> &history, const llm::Message &current,
                                           const QDate &date)
{
    QJsonArray out;
    const QString reminder_text = latest_reminder_text(date);
    QString last_reminder;
    auto append_reminder = [&]() {
        if (reminder_text == last_reminder)
            return;
        QJsonObject r;
        r.insert(QStringLiteral("role"), QStringLiteral("latest_reminder"));
        r.insert(QStringLiteral("content"), reminder_text);
        out.append(r);
        last_reminder = reminder_text;
    };

    for (int i = 0; i < history.size(); ++i) {
        const llm::Message &m = history.at(i);
        if (m.role != QLatin1String("user"))
            continue;
        if (!user_message_has_content(m))
            continue;
        if (i + 1 >= history.size())
            continue;
        const llm::Message &answer = history.at(i + 1);
        if (answer.role != QLatin1String("assistant"))
            continue;
        if (!assistant_message_usable(answer))
            continue;

        append_reminder();
        out.append(build_user_message(m, reminder_text));
        QJsonObject assistant;
        assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        assistant.insert(QStringLiteral("content"), build_assistant_content(answer));
        out.append(assistant);
        ++i;
    }

    append_reminder();
    out.append(build_user_message(current, reminder_text));
    return out;
}

/**
 * @brief       判断消息数组是否包含文件块
 *
 * @param[in]   {messages} const QJsonArray& 消息数组
 * @return      判断结果
 * @doxygen_sig_fp 396199a0e9e15b67
 */
bool DeepSeekAdapter::has_file_blocks(const QJsonArray &messages)
{
    for (const QJsonValue &mv : messages) {
        const QJsonObject m = mv.toObject();
        const QJsonValue content = m.value(QStringLiteral("content"));
        if (!content.isArray())
            continue;
        for (const QJsonValue &bv : content.toArray()) {
            const QString t = bv.toObject().value(QStringLiteral("type")).toString();
            if (t == QLatin1String("image") || t == QLatin1String("document"))
                return true;
        }
    }
    return false;
}

/**
 * @brief       构建不含 DeepSeek 扩展的纯文本消息数组，用于 Messages 与 Chat Completions 协议
 *
 * @param[in]   {history} const QVector<llm::Message>& 历史消息
 * @param[in]   {current} const llm::Message& 本轮用户消息
 * @return      消息数组
 * @doxygen_sig_fp 084a9ffbd25d433c
 */
QJsonArray DeepSeekAdapter::build_plain_messages(const QVector<llm::Message> &history, const llm::Message &current)
{
    // 只保留用户文本与助手正文，思考、工具块与附件不回放
    auto plain_text_of = [](const llm::Message &m) {
        if (m.role != QLatin1String("assistant"))
            return m.text;
        QString text;
        for (const llm::MessageBlock &b : m.blocks) {
            if (b.type == QLatin1String("text"))
                text += b.text;
        }
        return text.trimmed();
    };
    auto append_message = [&plain_text_of](QJsonArray *out, const llm::Message &m) {
        QJsonObject o;
        o.insert(QStringLiteral("role"), m.role == QLatin1String("user") ? QStringLiteral("user")
                                                                         : QStringLiteral("assistant"));
        o.insert(QStringLiteral("content"), plain_text_of(m));
        out->append(o);
    };

    QJsonArray out;
    for (int i = 0; i < history.size(); ++i) {
        const llm::Message &m = history.at(i);
        if (m.role != QLatin1String("user") || !user_message_has_content(m) || i + 1 >= history.size())
            continue;
        const llm::Message &answer = history.at(i + 1);
        if (answer.role != QLatin1String("assistant") || !assistant_message_usable(answer))
            continue;
        append_message(&out, m);
        append_message(&out, answer);
        ++i;
    }
    append_message(&out, current);
    return out;
}

/**
 * @brief       构建 anthropic-messages 协议提供商的请求体（不含 DeepSeek 扩展字段）
 *
 * @param[in]   {request} const llm::ChatRequest& 请求参数
 * @return      JSON 对象
 * @doxygen_sig_fp 701578c80a8e7d93
 */
QJsonObject DeepSeekAdapter::build_messages_body(const llm::ChatRequest &request)
{
    // Messages 协议要求 max_tokens；未设置时使用 8192
    QJsonObject body;
    body.insert(QStringLiteral("model"), request.model);
    if (!request.system.isEmpty())
        body.insert(QStringLiteral("system"), request.system);
    body.insert(QStringLiteral("max_tokens"), request.maxTokens > 0 ? request.maxTokens : 8192);
    body.insert(QStringLiteral("messages"), request.messages);
    body.insert(QStringLiteral("stream"), true);
    return body;
}

/**
 * @brief       构建 OpenAI Chat Completions 请求体，系统提示作为首条 system 消息
 *
 * @param[in]   {request} const llm::ChatRequest& 请求参数
 * @return      JSON 对象
 * @doxygen_sig_fp 64d81042864f042e
 */
QJsonObject DeepSeekAdapter::build_chat_completions_body(const llm::ChatRequest &request)
{
    QJsonArray messages;
    if (!request.system.isEmpty()) {
        QJsonObject system;
        system.insert(QStringLiteral("role"), QStringLiteral("system"));
        system.insert(QStringLiteral("content"), request.system);
        messages.append(system);
    }
    for (const QJsonValue &v : request.messages)
        messages.append(v);

    QJsonObject body;
    body.insert(QStringLiteral("model"), request.model);
    body.insert(QStringLiteral("messages"), messages);
    body.insert(QStringLiteral("stream"), true);
    if (request.maxTokens > 0)
        body.insert(QStringLiteral("max_tokens"), request.maxTokens);
    return body;
}

/**
 * @brief       构建 /messages 请求体 JSON
 *
 * @param[in]   {request} const llm::ChatRequest& 请求参数
 * @return      JSON 对象
 * @doxygen_sig_fp ce1dc5160fb77e87
 */
QJsonObject DeepSeekAdapter::build_request_body(const llm::ChatRequest &request)
{
    if (request.protocol == QLatin1String(protocol::kAnthropicMessages))
        return build_messages_body(request);
    if (request.protocol == QLatin1String(protocol::kOpenAiCompletions))
        return build_chat_completions_body(request);

    QJsonObject body;
    body.insert(QStringLiteral("model"),
                request.model.isEmpty() ? QString::fromLatin1(APP_DEFAULT_MODEL) : request.model);
    body.insert(QStringLiteral("system"),
                request.system.isEmpty() ? default_system_prompt() : request.system);
    body.insert(QStringLiteral("messages"), request.messages);

    QJsonObject thinking;
    thinking.insert(QStringLiteral("type"),
                    request.thinking ? QStringLiteral("enabled") : QStringLiteral("disabled"));
    body.insert(QStringLiteral("thinking"), thinking);

    QJsonObject safety;
    safety.insert(QStringLiteral("level"), QStringLiteral("high"));
    body.insert(QStringLiteral("safety_check"), safety);

    QJsonArray tools;
    QJsonObject read_url;
    read_url.insert(QStringLiteral("type"), QStringLiteral("deepseek_read_url"));
    read_url.insert(QStringLiteral("name"), QStringLiteral("deepseek_read_url"));
    tools.append(read_url);
    if (request.searchEnabled) {
        QJsonObject web_search;
        web_search.insert(QStringLiteral("type"), QStringLiteral("deepseek_web_search"));
        web_search.insert(QStringLiteral("name"), QStringLiteral("deepseek_web_search"));
        tools.append(web_search);
    }
    body.insert(QStringLiteral("tools"), tools);

    body.insert(QStringLiteral("stream"), true);
    if (request.titleEnabled) {
        QJsonObject title;
        title.insert(QStringLiteral("enabled"), true);
        body.insert(QStringLiteral("title"), title);
    }
    if (request.maxTokens > 0)
        body.insert(QStringLiteral("max_tokens"), request.maxTokens);
    return body;
}

/**
 * @brief       设置忙碌状态并发出通知
 *
 * @param[in]   {busy} bool 是否忙碌
 * @return      none
 * @doxygen_sig_fp 2b047a21958d88e4
 */
void DeepSeekAdapter::set_busy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busy_changed(m_busy);
}

/**
 * @brief       判断适配器当前是否在请求中
 *
 * @return      判断结果
 * @doxygen_sig_fp 5f5caf8e8e815507
 */
bool DeepSeekAdapter::is_busy() const
{
    return m_busy;
}

/**
 * @brief       清空当前回复的翻译状态
 *
 * @return      none
 * @doxygen_sig_fp 85d0fc577b7e5e81
 */
void DeepSeekAdapter::reset_reply()
{
    if (m_reply) {
        m_reply->disconnect(this);
        if (m_reply->isRunning())
            m_reply->abort();
        m_reply->deleteLater();
        m_reply.clear();
    }
}

/**
 * @brief       返回当前请求 ID
 *
 * @return      字符串结果
 * @doxygen_sig_fp add0dedcbaac4671
 */
QString DeepSeekAdapter::current_request_id() const
{
    if (!m_reply)
        return QString();
    QString id = QString::fromUtf8(m_reply->rawHeader("request-id"));
    if (id.isEmpty())
        id = QString::fromUtf8(m_reply->rawHeader("x-request-id"));
    return id;
}

/**
 * @brief       发送聊天请求并开始解析响应
 *
 * @param[in]   {request} const llm::ChatRequest& 请求参数
 * @return      none
 * @doxygen_sig_fp 43094c5152df3906
 */
void DeepSeekAdapter::send_request(const llm::ChatRequest &request)
{
    m_retry_timer.stop();
    reset_reply();
    m_idle_timer.stop();
    m_request = request;
    m_attempt = 0;
    m_error_handled = false;
    m_busy = false;
    set_busy(true);
    start_attempt();
}

/**
 * @brief       发起一次请求尝试
 *
 * @return      none
 * @doxygen_sig_fp dd7086f9117e53dd
 */
void DeepSeekAdapter::start_attempt()
{
    reset_reply();
    m_sse.reset();
    m_translator.reset();
    m_got_stop = false;
    m_had_output = false;
    m_error_handled = false;
    m_abort_reason = AbortReason::None;
    m_request_id.clear();
    m_stop_reason.clear();
    m_title.clear();
    m_usage = llm::Usage();
    m_error_body.clear();

    m_openai.reset();
    const QString base = normalize_base_url(m_request.baseUrl);
    QNetworkRequest req;
    if (m_request.protocol == QLatin1String(protocol::kOpenAiCompletions)) {
        req = QNetworkRequest(QUrl(base + QStringLiteral("/chat/completions")));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + m_request.apiKey.toUtf8());
        req.setRawHeader("content-type", "application/json");
        req.setRawHeader("accept", "text/event-stream");
        req.setRawHeader("user-agent", QByteArray("ai_chat/") + APP_VERSION);
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
        apply_gateway_headers(&req, m_request);
    } else if (m_request.protocol == QLatin1String(protocol::kAnthropicMessages)) {
        // 根地址已带 /v1 时只追加 /messages，否则追加 /v1/messages
        const QString path = base.endsWith(QLatin1String("/v1")) ? QStringLiteral("/messages")
                                                                  : QStringLiteral("/v1/messages");
        req = make_api_request(base + path, m_request.apiKey, false, true);
        apply_gateway_headers(&req, m_request);
    } else {
        req = make_api_request(base + QStringLiteral("/anthropic/v1/messages"), m_request.apiKey,
                               m_request.hasFileBlocks, true);
    }

    // 重新计算一次，确保标记与真实 messages 一致
    if (!m_request.hasFileBlocks)
        m_request.hasFileBlocks = has_file_blocks(m_request.messages);
    if (m_request.hasFileBlocks)
        req.setRawHeader("anthropic-beta", "files-api-2025-04-14");

    const QJsonObject body = build_request_body(m_request);
    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    m_reply = m_nam->post(req, payload);
    connect(m_reply, &QNetworkReply::readyRead, this, &DeepSeekAdapter::on_ready_read);
    connect(m_reply, &QNetworkReply::finished, this, &DeepSeekAdapter::on_finished);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, [this]() {
        const QString id = current_request_id();
        if (!id.isEmpty())
            m_request_id = id;
    });
    m_idle_timer.start();
}

/**
 * @brief       读取网络回复中的数据并喂给 SSE 解析器
 *
 * @return      none
 * @doxygen_sig_fp 4022607a3975540a
 */
void DeepSeekAdapter::on_ready_read()
{
    if (!m_reply || m_error_handled)
        return;
    m_idle_timer.start();
    const QString id = current_request_id();
    if (!id.isEmpty())
        m_request_id = id;
    const QByteArray data = m_reply->readAll();
    if (data.isEmpty())
        return;
    const int http_status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (http_status >= 300) {
        // 错误响应体是 JSON 而非 SSE，原样累积，交给 on_finished 解析服务端的错误说明
        m_error_body.append(data);
        return;
    }
    process_sse_bytes(data);
}

/**
 * @brief       解析一段 SSE 字节数据
 *
 * @param[in]   {data} const QByteArray& 数据内容
 * @return      none
 * @doxygen_sig_fp 939b6fb50c44699e
 */
void DeepSeekAdapter::process_sse_bytes(const QByteArray &data)
{
    const QVector<SseParser::Event> events = m_sse.feed(data);
    const bool openai = m_request.protocol == QLatin1String(protocol::kOpenAiCompletions);
    for (const SseParser::Event &ev : events) {
        if (m_error_handled)
            break;
        if (!openai) {
            handle_event(ev);
            continue;
        }
        // OpenAI 流先转换为 Messages 事件，再复用同一套翻译与统计
        for (const SseParser::Event &converted : m_openai.convert(ev)) {
            if (m_error_handled)
                break;
            handle_event(converted);
        }
    }
}

/**
 * @brief       处理一条 SSE 事件并分发外部信号
 *
 * @param[in]   {event} const SseParser::Event& 事件对象
 * @return      none
 * @doxygen_sig_fp e122c12bef912fc3
 */
void DeepSeekAdapter::handle_event(const SseParser::Event &event)
{
    if (event.type == QLatin1String("ping"))
        return;

    if (event.type == QLatin1String("error")) {
        const QJsonDocument doc = QJsonDocument::fromJson(event.data.toUtf8());
        llm::LlmError err;
        if (doc.isObject())
            err = llm::parse_sse_error_object(doc.object());
        else
            err = llm::make_error(llm::LlmErrorCode::Server, event.data);
        err.requestId = m_request_id;
        finish_with_error(err);
        return;
    }

    bool ok = true;
    QString err_text;
    const QVector<llm::StreamChunk> chunks =
        m_translator.process_event(event.type, event.data, &ok, &err_text);
    if (!ok) {
        llm::LlmError err = llm::make_error(llm::LlmErrorCode::MalformedResponse, err_text);
        err.requestId = m_request_id;
        finish_with_error(err);
        return;
    }
    for (const llm::StreamChunk &c : chunks) {
        switch (c.type) {
        case llm::StreamChunkType::TextDelta:
        case llm::StreamChunkType::ThinkingDelta:
        case llm::StreamChunkType::InputJsonDelta:
            m_had_output = true;
            break;
        default:
            break;
        }
        if (c.type == llm::StreamChunkType::MessageStop)
            m_got_stop = true;
        else if (c.type == llm::StreamChunkType::StopReason)
            m_stop_reason = c.stopReason;
        else if (c.type == llm::StreamChunkType::Title)
            m_title = c.title;
        else if (c.type == llm::StreamChunkType::Usage)
            m_usage = c.usage;
        emit chunk_received(c);
    }
}

/**
 * @brief       以错误结束当前请求
 *
 * @param[in]   {error} const llm::LlmError& 统一错误对象
 * @return      none
 * @doxygen_sig_fp 698eeff9d5c5edfe
 */
void DeepSeekAdapter::finish_with_error(const llm::LlmError &error)
{
    if (m_error_handled)
        return;
    m_error_handled = true;
    m_idle_timer.stop();
    reset_reply();
    m_sse.finish();
    handle_failure(error, true);
}

/**
 * @brief       处理网络回复结束事件
 *
 * @return      none
 * @doxygen_sig_fp 322ce44db81b8817
 */
void DeepSeekAdapter::on_finished()
{
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    if (reply != m_reply) {
        reply->deleteLater();
        return;
    }
    if (m_error_handled) {
        return;
    }
    m_idle_timer.stop();

    const QByteArray rest = reply->readAll();
    const int http_status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (http_status >= 300) {
        m_error_body.append(rest);
    } else if (!rest.isEmpty()) {
        process_sse_bytes(rest);
    }
    if (m_error_handled) {
        // process_sse_bytes 中可能已处理错误并释放 reply
        return;
    }

    const AbortReason abort_reason = m_abort_reason;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError nerr = reply->error();
    const QString net_error_text = reply->errorString();
    const QString req_id = current_request_id().isEmpty() ? m_request_id : current_request_id();

    // 流正常结束：未以空行结尾的帧丢弃
    m_sse.finish();

    reset_reply();
    m_error_handled = true;

    if (abort_reason == AbortReason::User) {
        llm::LlmError e = llm::make_error(llm::LlmErrorCode::Aborted);
        handle_failure(e, false);
        return;
    }
    if (abort_reason == AbortReason::Timeout) {
        llm::LlmError e = llm::make_error(llm::LlmErrorCode::Timeout,
                                          QStringLiteral("空闲超时（%1 秒）").arg(kIdleTimeoutMs / 1000));
        e.requestId = req_id;
        handle_failure(e, true);
        return;
    }

    if (status >= 300) {
        llm::LlmError err = llm::classify_http_error(status, m_error_body, req_id);
        handle_failure(err, true);
        return;
    }

    if (nerr != QNetworkReply::NoError) {
        llm::LlmError err = llm::classify_network_error(static_cast<int>(nerr));
        err.message = net_error_text;
        err.requestId = req_id;
        handle_failure(err, true);
        return;
    }

    if (m_translator.is_refused()) {
        set_busy(false);
        emit request_finished(m_translator.completed_blocks(), QStringLiteral("refusal"),
                              m_translator.usage(), m_title);
        return;
    }

    if (!m_got_stop) {
        llm::LlmError err = llm::make_error(llm::LlmErrorCode::StreamClosed,
                                            QStringLiteral("响应流在 message_stop 前结束"));
        err.requestId = req_id;
        handle_failure(err, true);
        return;
    }

    const QVector<llm::MessageBlock> blocks = m_translator.completed_blocks();
    if (blocks.isEmpty()) {
        llm::LlmError err = llm::make_error(llm::LlmErrorCode::EmptyResponse);
        err.requestId = req_id;
        handle_failure(err, true);
        return;
    }

    set_busy(false);
    emit request_finished(blocks, m_translator.stop_reason(), m_translator.usage(), m_title);
}

/**
 * @brief       对请求失败进行分类与重试
 *
 * @param[in]   {error} const llm::LlmError& 统一错误对象
 * @param[in]   {allowRetry} bool 是否允许自动重试
 * @return      none
 * @doxygen_sig_fp 7ce331b106a22a7d
 */
void DeepSeekAdapter::handle_failure(const llm::LlmError &error, bool allowRetry)
{
    if (allowRetry && retry_policy.should_retry(error, m_attempt, m_had_output)) {
        const int delay = retry_policy.delay_ms(m_attempt);
        ++m_attempt;
        m_retry_timer.start(delay);
        emit retry_scheduled(m_attempt, delay);
        return;
    }
    set_busy(false);
    emit request_failed(error, m_had_output);
}

/**
 * @brief       处理流式空闲超时
 *
 * @return      none
 * @doxygen_sig_fp eb45c9eba4487862
 */
void DeepSeekAdapter::on_idle_timeout()
{
    if (!m_reply)
        return;
    m_abort_reason = AbortReason::Timeout;
    m_reply->abort();
}

/**
 * @brief       到达重试时间后重新发起请求
 *
 * @return      none
 * @doxygen_sig_fp fe473260c2a08f22
 */
void DeepSeekAdapter::on_retry_timeout()
{
    if (!m_busy)
        return;
    start_attempt();
}

/**
 * @brief       中止当前请求
 *
 * @return      none
 * @doxygen_sig_fp 08863a96558bfb7f
 */
void DeepSeekAdapter::abort_request()
{
    m_retry_timer.stop();
    if (m_reply) {
        m_abort_reason = AbortReason::User;
        m_idle_timer.stop();
        m_reply->abort();
        return;
    }
    if (m_busy) {
        set_busy(false);
        m_error_handled = true;
        emit request_failed(llm::make_error(llm::LlmErrorCode::Aborted), m_had_output);
    }
}