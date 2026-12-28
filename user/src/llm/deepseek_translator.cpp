/**
 * @file        deepseek_translator.cpp
 * @brief       Anthropic SSE 事件翻译状态机实现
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
#include "llm/deepseek_translator.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

namespace {

/**
 * @brief       按候选键顺序读取字符串值
 *
 * @param[in]   {obj} const QJsonObject& JSON 对象
 * @param[in]   {keys} const QStringList& 候选键列表
 * @return      字符串结果
 * @doxygen_sig_fp 58f5dd488042bd01
 */
QString json_string_any(const QJsonObject &obj, const QStringList &keys)
{
    for (const QString &k : keys) {
        const QJsonValue v = obj.value(k);
        if (v.isString())
            return v.toString();
    }
    return QString();
}

/**
 * @brief       从 fetch 结果中提取正文文本
 *
 * @param[in]   {content} const QJsonObject& 结果内容对象
 * @return      字符串结果
 * @doxygen_sig_fp 962d4f10b5f1ded9
 */
QString extract_fetch_text(const QJsonObject &content)
{
    // 常见形态：content.text / content.content / content.data / content.source.data
    QString text = json_string_any(content, {QStringLiteral("text"), QStringLiteral("content"),
                                             QStringLiteral("markdown")});
    if (!text.isEmpty())
        return text;
    const QJsonObject source = content.value(QStringLiteral("source")).toObject();
    if (!source.isEmpty())
        text = json_string_any(source, {QStringLiteral("text"), QStringLiteral("content"),
                                        QStringLiteral("data")});
    if (!text.isEmpty())
        return text;
    const QJsonValue blocks = content.value(QStringLiteral("content"));
    if (blocks.isArray()) {
        // content 为 [{type:"text", text:...}] 之类
        QStringList parts;
        for (const QJsonValue &v : blocks.toArray()) {
            const QJsonObject o = v.toObject();
            const QString t = o.value(QStringLiteral("text")).toString();
            if (!t.isEmpty())
                parts.append(t);
        }
        text = parts.join(QLatin1Char('\n'));
    }
    return text;
}

} // namespace

/**
 * @brief       构造事件翻译器
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp f306100210fc1da7
 */
DeepSeekTranslator::DeepSeekTranslator() = default;

/**
 * @brief       重置事件翻译状态
 *
 * @return      none
 * @doxygen_sig_fp e5a6d3fa6eecc7db
 */
void DeepSeekTranslator::reset()
{
    m_blocks.clear();
    m_partial_json.clear();
    m_block_completed.clear();
    m_stopReason.clear();
    m_title.clear();
    m_usage = llm::Usage();
    m_finished = false;
    m_refused = false;
}

/**
 * @brief       解析文本引用对象
 *
 * @param[in]   {obj} const QJsonObject& JSON 对象
 * @return      引用对象
 * @doxygen_sig_fp fabcecb827b4332f
 */
llm::Citation DeepSeekTranslator::parse_citation(const QJsonObject &obj)
{
    llm::Citation c;
    c.type = obj.value(QStringLiteral("type")).toString();
    c.url = obj.value(QStringLiteral("url")).toString();
    c.title = obj.value(QStringLiteral("title")).toString();
    c.citedText = obj.value(QStringLiteral("cited_text")).toString();
    c.siteName = obj.value(QStringLiteral("site_name")).toString();
    c.snippet = obj.value(QStringLiteral("snippet")).toString();
    c.pageAge = obj.value(QStringLiteral("page_age")).toString();
    return c;
}

/**
 * @brief       解析 Token 用量对象
 *
 * @param[in]   {obj} const QJsonObject& JSON 对象
 * @param[in]   {usage} llm::Usage* Token 用量输出
 * @return      none
 * @doxygen_sig_fp 66bd6e8a6a0038ec
 */
void DeepSeekTranslator::parse_usage(const QJsonObject &obj, llm::Usage *usage)
{
    if (obj.isEmpty())
        return;
    usage->raw = obj;
    if (obj.contains(QStringLiteral("input_tokens")))
        usage->inputTokens = static_cast<qint64>(obj.value(QStringLiteral("input_tokens")).toDouble());
    if (obj.contains(QStringLiteral("output_tokens")))
        usage->outputTokens = static_cast<qint64>(obj.value(QStringLiteral("output_tokens")).toDouble());
    if (obj.contains(QStringLiteral("cache_read_input_tokens")))
        usage->cacheReadTokens = static_cast<qint64>(obj.value(QStringLiteral("cache_read_input_tokens")).toDouble());
    if (obj.contains(QStringLiteral("cache_creation_input_tokens")))
        usage->cacheCreationTokens = static_cast<qint64>(obj.value(QStringLiteral("cache_creation_input_tokens")).toDouble());
}

/**
 * @brief       解析 content_block_start 内容块
 *
 * @param[in]   {index} int 索引
 * @param[in]   {cb} const QJsonObject& JSON 对象
 * @return      解析出的内容块
 * @doxygen_sig_fp 61c3326b1db2951a
 */
llm::MessageBlock DeepSeekTranslator::parse_block_start(int index, const QJsonObject &cb)
{
    Q_UNUSED(index);
    llm::MessageBlock block;
    block.type = cb.value(QStringLiteral("type")).toString();
    block.raw = cb;

    if (block.type == QLatin1String("text")) {
        block.text = cb.value(QStringLiteral("text")).toString();
        const QJsonArray cites = cb.value(QStringLiteral("citations")).toArray();
        for (const QJsonValue &v : cites)
            block.citations.append(parse_citation(v.toObject()));
    } else if (block.type == QLatin1String("thinking")) {
        block.text = cb.value(QStringLiteral("thinking")).toString();
        if (block.text.isEmpty())
            block.text = cb.value(QStringLiteral("text")).toString();
        block.signature = cb.value(QStringLiteral("signature")).toString();
    } else if (block.type == QLatin1String("server_tool_use")) {
        block.id = cb.value(QStringLiteral("id")).toString();
        block.name = cb.value(QStringLiteral("name")).toString();
        block.input = cb.value(QStringLiteral("input")).toObject();
        block.kind = cb.value(QStringLiteral("kind")).toString();
        if (block.kind.isEmpty())
            block.kind = block.input.value(QStringLiteral("kind")).toString();
    } else if (block.type == QLatin1String("web_search_tool_result")) {
        block.toolUseId = cb.value(QStringLiteral("tool_use_id")).toString();
        const QJsonValue contentVal = cb.value(QStringLiteral("content"));
        if (contentVal.isArray()) {
            const QJsonArray arr = contentVal.toArray();
            for (const QJsonValue &v : arr) {
                const QJsonObject item = v.toObject();
                const QString t = item.value(QStringLiteral("type")).toString();
                if (t == QLatin1String("web_search_result")) {
                    llm::SearchResult r;
                    r.type = t;
                    r.title = item.value(QStringLiteral("title")).toString();
                    r.url = item.value(QStringLiteral("url")).toString();
                    r.snippet = item.value(QStringLiteral("snippet")).toString();
                    r.siteName = item.value(QStringLiteral("site_name")).toString();
                    r.siteIcon = item.value(QStringLiteral("site_icon")).toString();
                    r.pageAge = item.value(QStringLiteral("page_age")).toString();
                    block.results.append(r);
                } else if (t.contains(QStringLiteral("error")) || item.contains(QStringLiteral("error_code"))) {
                    block.isError = true;
                    block.errorCode = item.value(QStringLiteral("error_code")).toString();
                    block.errorMessage = item.value(QStringLiteral("message")).toString(block.errorCode);
                }
            }
        } else if (contentVal.isObject()) {
            const QJsonObject item = contentVal.toObject();
            if (item.value(QStringLiteral("type")).toString().contains(QStringLiteral("error"))
                || item.contains(QStringLiteral("error_code"))) {
                block.isError = true;
                block.errorCode = item.value(QStringLiteral("error_code")).toString();
                block.errorMessage = item.value(QStringLiteral("message")).toString(block.errorCode);
            }
        }
    } else if (block.type == QLatin1String("web_fetch_tool_result")) {
        block.toolUseId = cb.value(QStringLiteral("tool_use_id")).toString();
        const QJsonValue contentVal = cb.value(QStringLiteral("content"));
        QJsonObject content = contentVal.isObject() ? contentVal.toObject() : QJsonObject();
        const QString ctype = content.value(QStringLiteral("type")).toString();
        if (contentVal.isObject() && ctype == QLatin1String("web_fetch_result")) {
            block.fetch.url = content.value(QStringLiteral("url")).toString();
            const QJsonObject inner = content.value(QStringLiteral("content")).toObject();
            // inner 可能是文档对象 {title, source:{...}, content:...} 或直接是字符串
            if (!inner.isEmpty()) {
                block.fetch.title = inner.value(QStringLiteral("title")).toString();
                block.fetch.text = extract_fetch_text(inner);
                block.fetch.mediaType = inner.value(QStringLiteral("media_type")).toString();
            }
            if (block.fetch.title.isEmpty())
                block.fetch.title = content.value(QStringLiteral("title")).toString();
            if (block.fetch.text.isEmpty())
                block.fetch.text = extract_fetch_text(content);
            block.fetch.publishedAt = content.value(QStringLiteral("published_at")).toString();
            if (block.fetch.publishedAt.isEmpty())
                block.fetch.publishedAt = cb.value(QStringLiteral("published_at")).toString();
            block.resultSignature = content.value(QStringLiteral("signature")).toString();
            if (block.resultSignature.isEmpty())
                block.resultSignature = cb.value(QStringLiteral("signature")).toString();
        } else if (contentVal.isObject() && ctype.contains(QStringLiteral("error"))) {
            block.isError = true;
            block.errorCode = content.value(QStringLiteral("error_code")).toString();
            block.errorMessage = content.value(QStringLiteral("message")).toString(block.errorCode);
        } else if (contentVal.isObject() && content.isEmpty()) {
            block.isError = true;
            block.errorCode = QStringLiteral("empty_result");
        } else {
            // 某些实现可能把错误信息直接放在顶层
            if (cb.value(QStringLiteral("is_error")).toBool()) {
                block.isError = true;
                block.errorCode = cb.value(QStringLiteral("error_code")).toString();
                block.errorMessage = cb.value(QStringLiteral("message")).toString(block.errorCode);
            }
        }
    }
    return block;
}

/**
 * @brief       处理内容块增量事件
 *
 * @param[in]   {index} int 索引
 * @param[in]   {delta} const QJsonObject& 增量对象
 * @param[out]  {out} QVector<llm::StreamChunk>* 输出结果
 * @return      none
 * @doxygen_sig_fp 66fb505b3779b41d
 */
void DeepSeekTranslator::handle_block_delta(int index, const QJsonObject &delta,
                                            QVector<llm::StreamChunk> *out)
{
    const QString dtype = delta.value(QStringLiteral("type")).toString();
    auto it = m_blocks.find(index);
    if (it == m_blocks.end()) {
        // 未收到 content_block_start，忽略增量
        return;
    }
    llm::MessageBlock &block = it.value();
    if (dtype == QLatin1String("text_delta")) {
        const QString t = delta.value(QStringLiteral("text")).toString();
        block.text += t;
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::TextDelta;
        c.index = index;
        c.text = t;
        out->append(c);
    } else if (dtype == QLatin1String("thinking_delta")) {
        const QString t = delta.value(QStringLiteral("thinking")).toString();
        block.text += t;
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::ThinkingDelta;
        c.index = index;
        c.text = t;
        out->append(c);
    } else if (dtype == QLatin1String("signature_delta")) {
        const QString s = delta.value(QStringLiteral("signature")).toString();
        block.signature += s;
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::SignatureDelta;
        c.index = index;
        c.signature = s;
        out->append(c);
    } else if (dtype == QLatin1String("citations_delta")) {
        const llm::Citation cite = parse_citation(delta.value(QStringLiteral("citation")).toObject());
        block.citations.append(cite);
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::CitationDelta;
        c.index = index;
        c.citation = cite;
        out->append(c);
    } else if (dtype == QLatin1String("input_json_delta")) {
        const QString pj = delta.value(QStringLiteral("partial_json")).toString();
        m_partial_json[index] += pj;
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::InputJsonDelta;
        c.index = index;
        c.partialJson = pj;
        out->append(c);
    }
}

/**
 * @brief       处理内容块结束事件
 *
 * @param[in]   {index} int 索引
 * @param[out]  {out} QVector<llm::StreamChunk>* 输出结果
 * @return      none
 * @doxygen_sig_fp f3d59fbe8477c234
 */
void DeepSeekTranslator::handle_block_stop(int index, QVector<llm::StreamChunk> *out)
{
    auto it = m_blocks.find(index);
    if (it == m_blocks.end())
        return;
    llm::MessageBlock &block = it.value();
    if (block.type == QLatin1String("server_tool_use") && m_partial_json.contains(index)) {
        const QString pj = m_partial_json.value(index).trimmed();
        if (!pj.isEmpty()) {
            const QJsonDocument doc = QJsonDocument::fromJson(pj.toUtf8());
            if (doc.isObject()) {
                block.input = doc.object();
                if (block.kind.isEmpty())
                    block.kind = block.input.value(QStringLiteral("kind")).toString();
            }
        }
    }
    m_block_completed[index] = true;

    llm::StreamChunk c;
    c.type = llm::StreamChunkType::BlockStop;
    c.index = index;
    c.block = block;
    out->append(c);
}

/**
 * @brief       解析单条 SSE 事件并生成流式块
 *
 * @param[in]   {event} const QString& 事件对象
 * @param[in]   {data} const QString& 数据内容
 * @param[out]  {ok} bool* 是否成功输出
 * @param[out]  {error} QString* 错误信息输出
 * @return      流式块列表
 * @doxygen_sig_fp 39e289253d03f176
 */
QVector<llm::StreamChunk> DeepSeekTranslator::process_event(const QString &event, const QString &data,
                                                           bool *ok, QString *error)
{
    QVector<llm::StreamChunk> out;
    if (ok)
        *ok = true;

    const QByteArray raw = data.trimmed().toUtf8();
    if (raw.isEmpty())
        return out;

    QJsonParseError perr;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (ok)
            *ok = false;
        if (error)
            *error = QStringLiteral("Malformed SSE JSON: ") + perr.errorString();
        return out;
    }

    const QJsonObject obj = doc.object();
    QString type = event.trimmed();
    if (type.isEmpty() || type == QLatin1String("message"))
        type = obj.value(QStringLiteral("type")).toString();
    if (type.isEmpty())
        return out;

    if (type == QLatin1String("ping"))
        return out;

    if (type == QLatin1String("message_start")) {
        const QJsonObject msg = obj.value(QStringLiteral("message")).toObject();
        if (msg.contains(QStringLiteral("usage")))
            parse_usage(msg.value(QStringLiteral("usage")).toObject(), &m_usage);
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::MessageStart;
        out.append(c);
        return out;
    }

    if (type == QLatin1String("content_block_start")) {
        const int index = obj.value(QStringLiteral("index")).toInt(-1);
        if (index < 0)
            return out;
        const QJsonObject cb = obj.value(QStringLiteral("content_block")).toObject();
        llm::MessageBlock block = parse_block_start(index, cb);
        m_blocks[index] = block;
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::BlockStart;
        c.index = index;
        c.block = block;
        out.append(c);
        return out;
    }

    if (type == QLatin1String("content_block_delta")) {
        const int index = obj.value(QStringLiteral("index")).toInt(-1);
        if (index < 0)
            return out;
        handle_block_delta(index, obj.value(QStringLiteral("delta")).toObject(), &out);
        return out;
    }

    if (type == QLatin1String("content_block_stop")) {
        const int index = obj.value(QStringLiteral("index")).toInt(-1);
        if (index >= 0)
            handle_block_stop(index, &out);
        return out;
    }

    if (type == QLatin1String("message_delta")) {
        const QJsonObject delta = obj.value(QStringLiteral("delta")).toObject();
        const QString stopReason = delta.value(QStringLiteral("stop_reason")).toString();
        if (!stopReason.isEmpty()) {
            m_stopReason = stopReason;
            if (stopReason == QLatin1String("refusal"))
                m_refused = true;
            llm::StreamChunk c;
            c.type = llm::StreamChunkType::StopReason;
            c.stopReason = stopReason;
            out.append(c);
        }
        // 与 chat-demo 一致：仅在正常结束（end_turn / max_tokens）时采用标题，并去除首尾空白
        const bool title_allowed = stopReason == QLatin1String("end_turn")
            || stopReason == QLatin1String("max_tokens");
        QString title;
        if (title_allowed) {
            const QJsonValue titleVal = delta.value(QStringLiteral("title"));
            if (titleVal.isString()) {
                title = titleVal.toString();
            } else if (titleVal.isObject()) {
                const QJsonObject t = titleVal.toObject();
                title = t.value(QStringLiteral("title")).toString();
                if (title.isEmpty())
                    title = t.value(QStringLiteral("text")).toString();
                if (title.isEmpty())
                    title = t.value(QStringLiteral("value")).toString();
            }
            if (title.isEmpty()) {
                const QJsonValue topTitle = obj.value(QStringLiteral("title"));
                if (topTitle.isString())
                    title = topTitle.toString();
            }
            title = title.trimmed();
        }
        if (!title.isEmpty()) {
            m_title = title;
            llm::StreamChunk c;
            c.type = llm::StreamChunkType::Title;
            c.title = title;
            out.append(c);
        }
        QJsonObject usageObj;
        if (obj.value(QStringLiteral("usage")).isObject())
            usageObj = obj.value(QStringLiteral("usage")).toObject();
        else if (delta.value(QStringLiteral("usage")).isObject())
            usageObj = delta.value(QStringLiteral("usage")).toObject();
        if (!usageObj.isEmpty()) {
            parse_usage(usageObj, &m_usage);
            llm::StreamChunk c;
            c.type = llm::StreamChunkType::Usage;
            c.usage = m_usage;
            out.append(c);
        }
        return out;
    }

    if (type == QLatin1String("message_stop")) {
        m_finished = true;
        llm::StreamChunk c;
        c.type = llm::StreamChunkType::MessageStop;
        out.append(c);
        return out;
    }

    // 未知事件与 ping 忽略
    return out;
}

/**
 * @brief       返回已完成的内容块列表
 *
 * @return      内容块列表
 * @doxygen_sig_fp b5d09599e2f796ef
 */
QVector<llm::MessageBlock> DeepSeekTranslator::completed_blocks() const
{
    QVector<llm::MessageBlock> result;
    for (auto it = m_blocks.constBegin(); it != m_blocks.constEnd(); ++it) {
        const llm::MessageBlock &b = it.value();
        if (m_refused && (b.type == QLatin1String("text") || b.type == QLatin1String("thinking")))
            continue;
        result.append(b);
    }
    return result;
}