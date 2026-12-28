/**
 * @file        openai_stream.cpp
 * @brief       OpenAI Chat Completions 流式帧转换实现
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
#include "llm/openai_stream.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

/**
 * @brief       构造 SSE 事件，数据为紧凑 JSON
 *
 * @param[in]   {type} const QString& 事件类型
 * @param[in]   {data} const QJsonObject& 事件数据
 * @return      SSE 事件
 * @doxygen_sig_fp 149c2148f2b3e6b4
 */
SseParser::Event make_event(const QString &type, const QJsonObject &data)
{
    SseParser::Event ev;
    ev.type = type;
    ev.data = QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact));
    return ev;
}

/**
 * @brief       将 OpenAI finish_reason 映射为 Messages 的 stop_reason
 *
 * @param[in]   {reason} const QString& finish_reason
 * @return      stop_reason
 * @doxygen_sig_fp 85c5f0848246c36f
 */
QString map_finish_reason(const QString &reason)
{
    if (reason == QLatin1String("length"))
        return QStringLiteral("max_tokens");
    if (reason == QLatin1String("content_filter"))
        return QStringLiteral("refusal");
    if (reason == QLatin1String("tool_calls") || reason == QLatin1String("function_call"))
        return QStringLiteral("tool_use");
    return QStringLiteral("end_turn");
}

/**
 * @brief       将 OpenAI usage 转换为 message_delta 的 usage 字段
 *
 * OpenAI 的 prompt_tokens 包含缓存命中部分，这里折算为 Messages 的 input_tokens（不含缓存读取）。
 *
 * @param[in]   {frame} const QJsonObject& 流式帧
 * @param[out]  {out} QVector<SseParser::Event>* 事件输出
 * @return      none
 * @doxygen_sig_fp f6aee45f92b09783
 */
void append_usage(const QJsonObject &frame, QVector<SseParser::Event> *out)
{
    const QJsonValue usageVal = frame.value(QStringLiteral("usage"));
    if (!usageVal.isObject())
        return;
    const QJsonObject usage = usageVal.toObject();
    const int cached = usage.value(QStringLiteral("prompt_tokens_details")).toObject()
                           .value(QStringLiteral("cached_tokens")).toInt();
    const int prompt = usage.value(QStringLiteral("prompt_tokens")).toInt();

    QJsonObject u;
    u.insert(QStringLiteral("input_tokens"), qMax(0, prompt - cached));
    u.insert(QStringLiteral("output_tokens"), usage.value(QStringLiteral("completion_tokens")).toInt());
    u.insert(QStringLiteral("cache_read_input_tokens"), cached);
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("message_delta"));
    o.insert(QStringLiteral("delta"), QJsonObject());
    o.insert(QStringLiteral("usage"), u);
    out->append(make_event(QStringLiteral("message_delta"), o));
}

} // namespace

/**
 * @brief       转换一条 SSE 事件
 *
 * @param[in]   {event} const SseParser::Event& 原始 SSE 事件
 * @return      需要依次交给翻译器的事件列表
 * @doxygen_sig_fp a65970782e68b3c6
 */
QVector<SseParser::Event> OpenAiStreamConverter::convert(const SseParser::Event &event)
{
    QVector<SseParser::Event> out;
    if (m_stopped)
        return out;
    if (event.type == QLatin1String("error")) {
        m_stopped = true;
        out.append(event);
        return out;
    }

    const QString payload = event.data.trimmed();
    if (payload == QLatin1String("[DONE]")) {
        close_block(&out);
        // 只有收到真实 finish_reason 才发 message_stop；无 finish_reason 的 [DONE] 属于异常断流，交由适配器报 StreamClosed
        if (m_stop_sent) {
            out.append(make_event(QStringLiteral("message_stop"),
                                  QJsonObject{{QStringLiteral("type"), QStringLiteral("message_stop")}}));
        }
        m_stopped = true;
        return out;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(payload.toUtf8());
    if (!doc.isObject()) {
        m_stopped = true;
        SseParser::Event bad;
        bad.type = QStringLiteral("error");
        bad.data = QStringLiteral("{\"error\":{\"type\":\"malformed\",\"message\":\"流式数据不是有效的 JSON\"}}");
        out.append(bad);
        return out;
    }
    const QJsonObject frame = doc.object();
    if (frame.contains(QStringLiteral("error"))) {
        m_stopped = true;
        SseParser::Event err;
        err.type = QStringLiteral("error");
        err.data = QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact));
        out.append(err);
        return out;
    }

    if (!m_started) {
        m_started = true;
        QJsonObject message;
        message.insert(QStringLiteral("id"), frame.value(QStringLiteral("id")).toString());
        message.insert(QStringLiteral("type"), QStringLiteral("message"));
        message.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("message_start"));
        o.insert(QStringLiteral("message"), message);
        out.append(make_event(QStringLiteral("message_start"), o));
    }

    // usage 通常单独出现在 finish 之后、[DONE] 之前的空 choices 帧中
    append_usage(frame, &out);
    const QJsonArray choices = frame.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty())
        return out;
    const QJsonObject choice = choices.first().toObject();
    const QJsonObject delta = choice.value(QStringLiteral("delta")).toObject();

    // 本工程 OpenAI 请求不声明工具，转换器也不支持 tool_use：明确报错而非静默丢弃
    const QJsonValue tool_calls = delta.value(QStringLiteral("tool_calls"));
    if (tool_calls.isArray() && !tool_calls.toArray().isEmpty()) {
        SseParser::Event err;
        err.type = QStringLiteral("error");
        err.data = QStringLiteral("{\"error\":{\"type\":\"invalid_request_error\",\"message\":\"OpenAI 兼容协议暂不支持工具调用返回\"}}");
        m_stopped = true;
        out.append(err);
        return out;
    }

    // 思考内容：reasoning_content 为 DeepSeek 与多数兼容服务的约定字段
    const QString reasoning = delta.value(QStringLiteral("reasoning_content")).toString();
    if (!reasoning.isEmpty()) {
        open_block(QStringLiteral("thinking"), &out);
        QJsonObject d;
        d.insert(QStringLiteral("type"), QStringLiteral("thinking_delta"));
        d.insert(QStringLiteral("thinking"), reasoning);
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("content_block_delta"));
        o.insert(QStringLiteral("index"), m_open_index);
        o.insert(QStringLiteral("delta"), d);
        out.append(make_event(QStringLiteral("content_block_delta"), o));
    }

    const QString text = delta.value(QStringLiteral("content")).toString();
    if (!text.isEmpty()) {
        open_block(QStringLiteral("text"), &out);
        QJsonObject d;
        d.insert(QStringLiteral("type"), QStringLiteral("text_delta"));
        d.insert(QStringLiteral("text"), text);
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("content_block_delta"));
        o.insert(QStringLiteral("index"), m_open_index);
        o.insert(QStringLiteral("delta"), d);
        out.append(make_event(QStringLiteral("content_block_delta"), o));
    }

    const QJsonValue finish = choice.value(QStringLiteral("finish_reason"));
    if (finish.isString() && !m_stop_sent) {
        close_block(&out);
        QJsonObject d;
        d.insert(QStringLiteral("stop_reason"), map_finish_reason(finish.toString()));
        QJsonObject o;
        o.insert(QStringLiteral("type"), QStringLiteral("message_delta"));
        o.insert(QStringLiteral("delta"), d);
        out.append(make_event(QStringLiteral("message_delta"), o));
        m_stop_sent = true;
    }
    return out;
}

/**
 * @brief       重置转换状态，开始新的一次请求
 *
 * @return      none
 * @doxygen_sig_fp 72b09dc6c80dd8cf
 */
void OpenAiStreamConverter::reset()
{
    m_started = false;
    m_stopped = false;
    m_stop_sent = false;
    m_next_index = 0;
    m_open_index = -1;
    m_open_kind.clear();
}

/**
 * @brief       流 EOF 兜底补发结束事件
 *
 * 若已收到 finish_reason 但未收到 [DONE]，补发 message_stop；
 * 若从未收到 finish_reason，只关闭未闭合内容块，不伪造 message_stop。
 *
 * @return      兜底产生的 Messages 风格事件
 * @doxygen_sig_fp bec1446a193b2084
 */
QVector<SseParser::Event> OpenAiStreamConverter::finish()
{
    QVector<SseParser::Event> out;
    if (m_stopped)
        return out;
    close_block(&out);
    if (m_stop_sent) {
        out.append(make_event(QStringLiteral("message_stop"),
                              QJsonObject{{QStringLiteral("type"), QStringLiteral("message_stop")}}));
        m_stopped = true;
    }
    return out;
}

/**
 * @brief       关闭当前打开的内容块
 *
 * @param[out]  {out} QVector<SseParser::Event>* 事件输出
 * @return      none
 * @doxygen_sig_fp 3fe69db51647322e
 */
void OpenAiStreamConverter::close_block(QVector<SseParser::Event> *out)
{
    if (m_open_index < 0)
        return;
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("content_block_stop"));
    o.insert(QStringLiteral("index"), m_open_index);
    out->append(make_event(QStringLiteral("content_block_stop"), o));
    m_open_index = -1;
    m_open_kind.clear();
}

/**
 * @brief       打开新的内容块，类型不同时先关闭旧块
 *
 * @param[in]   {kind} const QString& 块类型：text 或 thinking
 * @param[out]  {out} QVector<SseParser::Event>* 事件输出
 * @return      none
 * @doxygen_sig_fp 84a18274db03d7e5
 */
void OpenAiStreamConverter::open_block(const QString &kind, QVector<SseParser::Event> *out)
{
    if (m_open_index >= 0 && m_open_kind == kind)
        return;
    close_block(out);
    QJsonObject block;
    block.insert(QStringLiteral("type"), kind);
    if (kind == QLatin1String("thinking"))
        block.insert(QStringLiteral("thinking"), QString());
    else
        block.insert(QStringLiteral("text"), QString());
    m_open_index = m_next_index++;
    m_open_kind = kind;
    QJsonObject o;
    o.insert(QStringLiteral("type"), QStringLiteral("content_block_start"));
    o.insert(QStringLiteral("index"), m_open_index);
    o.insert(QStringLiteral("content_block"), block);
    out->append(make_event(QStringLiteral("content_block_start"), o));
}
