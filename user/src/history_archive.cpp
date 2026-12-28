/**
 * @file        history_archive.cpp
 * @brief       历史会话 ZIP 导入导出实现：ai_chat 会话与 export_format_version 3 归档之间的双向转换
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

#include "llm/llm_types.h"
#include "session_store.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <private/qzipreader_p.h>
#include <private/qzipwriter_p.h>

namespace {

const char kManifestPath[] = "manifest.json";
const char kIndexPath[] = "chat_session_index.json";
const char kUserPath[] = "user.json";
const int kFormatVersion = 3;
/// ZIP 单条 JSON 解压大小上限（16 MB）
const qint64 kMaxJsonEntrySize = 16LL * 1024 * 1024;
/// ZIP 单张图片解压大小上限（128 MB）
const qint64 kMaxImageEntrySize = 128LL * 1024 * 1024;
/// 单次导入图片累计解压总字节预算（1 GB），防止 Zip Bomb 撑爆内存
const qint64 kMaxTotalImageBytes = 1024LL * 1024 * 1024;

/// 错误文案与 chat-demo 保持一致，方便用户对照
const QString kErrUnrecognized = QStringLiteral("无法识别该文件，请选择 DeepSeek 导出的历史对话 ZIP 文件");
const QString kErrNewerVersion = QStringLiteral("文件版本过新，请升级后再导入");
const QString kErrInvalidVersion = QStringLiteral("文件版本无效，无法导入");
const QString kErrIncomplete = QStringLiteral("文件内容不完整，无法导入");
const QString kErrInvalidBranches = QStringLiteral("文件中的消息分支已损坏，无法导入");
const QString kErrInvalidJson = QStringLiteral("文件不是有效的 JSON");
const QString kErrInvalidFiles = QStringLiteral("文件中的附件数据已损坏，无法导入");

/// 需要写入 ZIP 的图片原件：归档条目名与本地源文件
struct ImageJob {
    QString entry;
    QString source;
};

/**
 * @brief       写入错误信息并返回失败
 *
 * @param[out]  {error} QString* 错误信息输出
 * @param[in]   {message} const QString& 错误文案
 * @return      始终为 false
 * @doxygen_sig_fp 4096cb230ee413e8
 */
bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

/**
 * @brief       计算 ZIP 使用的 CRC-32
 *
 * @param[in]   {data} const QByteArray& 原始字节
 * @return      CRC-32 校验值
 * @doxygen_sig_fp ac350db6e6557e07
 */
quint32 crc32_of(const QByteArray &data)
{
    static const std::array<quint32, 256> table = [] {
        std::array<quint32, 256> t{};
        for (quint32 i = 0; i < 256; ++i) {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[i] = c;
        }
        return t;
    }();
    quint32 crc = 0xFFFFFFFFu;
    for (const char byte : data)
        crc = table[(crc ^ static_cast<quint8>(byte)) & 0xFFu] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

/**
 * @brief       将时间格式化为归档要求的 UTC 毫秒格式（Z 结尾）
 *
 * @param[in]   {value} const QDateTime& 时间
 * @return      字符串结果
 * @doxygen_sig_fp 7ea28ccf289bd810
 */
QString archive_time(const QDateTime &value)
{
    return value.toUTC().toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
}

/**
 * @brief       解析本地保存的消息时间（无时区的 ISO 字符串）
 *
 * @param[in]   {value} const QString& 时间字符串
 * @return      本地时间，无法解析时为当前时间
 * @doxygen_sig_fp 943208e49a086d4a
 */
QDateTime local_time_of(const QString &value)
{
    const QDateTime dt = QDateTime::fromString(value, Qt::ISODateWithMs);
    return dt.isValid() ? dt : QDateTime::currentDateTime();
}

/**
 * @brief       解析归档中的时间：UTC、Z 结尾、可选小数秒
 *
 * @param[in]   {value} const QJsonValue& JSON 值
 * @param[out]  {ok} bool* 是否解析成功
 * @return      解析出的时间
 * @doxygen_sig_fp d54392a1988fd002
 */
QDateTime parse_archive_time(const QJsonValue &value, bool *ok)
{
    static const QRegularExpression pattern(
        QStringLiteral("^(\\d{4}-\\d{2}-\\d{2}T\\d{2}:\\d{2}:\\d{2})(?:\\.(\\d+))?Z$"));
    const QRegularExpressionMatch match = pattern.match(value.toString());
    *ok = value.isString() && match.hasMatch();
    if (!*ok)
        return {};
    const QString millis = (match.captured(2) + QStringLiteral("000")).left(3);
    const QDateTime dt = QDateTime::fromString(
        match.captured(1) + QStringLiteral(".") + millis + QStringLiteral("Z"), Qt::ISODateWithMs);
    *ok = dt.isValid();
    return dt;
}

/**
 * @brief       解析 JSON 中的非负整数
 *
 * @param[in]   {value} const QJsonValue& JSON 值
 * @param[out]  {out} qint64* 输出结果
 * @return      是否为合法的非负整数
 * @doxygen_sig_fp 702ca1d750eaee29
 */
bool json_count(const QJsonValue &value, qint64 *out)
{
    if (!value.isDouble())
        return false;
    const double number = value.toDouble();
    if (number < 0 || number != std::floor(number) || number > 9007199254740991.0)
        return false;
    *out = static_cast<qint64>(number);
    return true;
}

/**
 * @brief       判断字符串能否安全地用作条目名片段或本地目录名
 *
 * @param[in]   {id} const QString& 待检查的字符串
 * @return      是否安全
 * @doxygen_sig_fp 60473bef51a17a5b
 */
bool is_safe_segment(const QString &id)
{
    if (id.isEmpty() || id.size() > 128 || id == QLatin1String(".") || id == QLatin1String(".."))
        return false;
    if (id.contains(QLatin1String("..")))
        return false;
    return !id.contains(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]")));
}

/**
 * @brief       判断归档条目名是否安全，禁止绝对路径、反斜杠与 .. 片段
 *
 * @param[in]   {path} const QString& 条目名
 * @return      是否安全
 * @doxygen_sig_fp 8dd09a2658d1b7b4
 */
bool is_safe_entry(const QString &path)
{
    if (path.isEmpty() || path.startsWith(QLatin1Char('/')) || path.contains(QLatin1Char('\\')))
        return false;
    for (const QString &part : path.split(QLatin1Char('/'))) {
        if (part == QLatin1String(".."))
            return false;
    }
    return true;
}

/**
 * @brief       归档条目名片段：路径分隔符替换为下划线，空值与 . / .. 映射为 unnamed，并按 NFC 规范化
 *
 * @param[in]   {name} const QString& 原始名称
 * @return      字符串结果
 * @doxygen_sig_fp 3e39df564eb79b10
 */
QString archive_name(const QString &name)
{
    QString result = name;
    result.replace(QLatin1Char('/'), QLatin1Char('_'));
    result.replace(QLatin1Char('\\'), QLatin1Char('_'));
    if (result.isEmpty() || result == QLatin1String(".") || result == QLatin1String(".."))
        result = QStringLiteral("unnamed");
    return result;
}

/**
 * @brief       生成图片原件在归档中的条目名：chat_sessions/{session}_files/{file}_{name}
 *
 * @param[in]   {sessionId} const QString& 会话 ID
 * @param[in]   {fileId} const QString& 附件 ID
 * @param[in]   {fileName} const QString& 附件文件名
 * @return      字符串结果
 * @doxygen_sig_fp 3e5ca637d4d351e7
 */
QString image_entry_path(const QString &sessionId, const QString &fileId, const QString &fileName)
{
    return (QStringLiteral("chat_sessions/") + sessionId + QStringLiteral("_files/") + archive_name(fileId) +
            QLatin1Char('_') + archive_name(fileName))
        .normalized(QString::NormalizationForm_C);
}

/**
 * @brief       生成本地磁盘可用的文件名，去掉 Windows 不允许的字符
 *
 * @param[in]   {name} const QString& 原始文件名
 * @return      字符串结果
 * @doxygen_sig_fp c0bcdb48db7d4482
 */
QString local_file_name(const QString &name)
{
    QString result = name;
    for (const QChar c : QStringLiteral("\\/:*?\"<>|"))
        result.replace(c, QLatin1Char('_'));
    if (result.isEmpty() || result == QLatin1String(".") || result == QLatin1String(".."))
        result = QStringLiteral("file");
    return result;
}

/**
 * @brief       空字符串转为 JSON null，其余转为字符串
 *
 * @param[in]   {text} const QString& 文本内容
 * @return      JSON 值
 * @doxygen_sig_fp 63715945cae36283
 */
QJsonValue null_or(const QString &text)
{
    return text.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(text);
}

/**
 * @brief       生成 JSON 对象形式的片段
 *
 * @param[in]   {type} const QString& 片段类型
 * @return      JSON 对象
 * @doxygen_sig_fp 54e871b055e310c0
 */
QJsonObject fragment_of(const QString &type)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), type);
    return o;
}

/**
 * @brief       将归档的 ISO 时间转换为 ai_chat 本地消息时间
 *
 * @param[in]   {value} const QDateTime& UTC 时间
 * @return      字符串结果
 * @doxygen_sig_fp 2da7c4f56ad9d298
 */
QString local_iso_of(const QDateTime &value)
{
    return value.toLocalTime().toString(Qt::ISODateWithMs);
}

/**
 * @brief       将结果来源的页面时间（ISO 字符串）转换为归档时间，无法解析时为 null
 *
 * @param[in]   {pageAge} const QString& 页面时间
 * @return      JSON 值
 * @doxygen_sig_fp ef5b0fdaf66afb4d
 */
QJsonValue published_of(const QString &pageAge)
{
    const QDateTime dt = QDateTime::fromString(pageAge, Qt::ISODate);
    return dt.isValid() ? QJsonValue(archive_time(dt)) : QJsonValue(QJsonValue::Null);
}

/**
 * @brief       判断归档格式中的 ZIP 条目是否为会话 JSON
 *
 * @param[in]   {path} const QString& 条目名
 * @param[out]  {id} QString* 会话 ID
 * @return      是否匹配
 * @doxygen_sig_fp c6aecabf9bb0beb4
 */
bool session_path_id(const QString &path, QString *id)
{
    static const QRegularExpression pattern(QStringLiteral("^chat_sessions/([^/]+)\\.json$"));
    const QRegularExpressionMatch match = pattern.match(path);
    if (!match.hasMatch())
        return false;
    *id = match.captured(1);
    return true;
}

/**
 * @brief       判断归档条目是否为会话图片目录下的文件，并返回所属会话 ID
 *
 * @param[in]   {path} const QString& 条目名
 * @param[out]  {owner} QString* 所属会话 ID
 * @return      是否匹配
 * @doxygen_sig_fp f0df813d685bfac6
 */
bool image_owner_of(const QString &path, QString *owner)
{
    static const QRegularExpression pattern(QStringLiteral("^chat_sessions/([^/]+)_files/.+$"));
    const QRegularExpressionMatch match = pattern.match(path);
    if (!match.hasMatch())
        return false;
    *owner = match.captured(1);
    return true;
}

/**
 * @brief       将消息的回复状态转换为归档状态
 *
 * @param[in]   {m} const llm::Message& 助手消息
 * @return      字符串结果
 * @doxygen_sig_fp 294824d4b47e127f
 */
QString archive_reply_status(const llm::Message &m)
{
    if (m.status == QLatin1String("refusal") || m.stopReason == QLatin1String("refusal"))
        return QStringLiteral("CONTENT_FILTER");
    if (m.status == QLatin1String("done"))
        return m.stopReason == QLatin1String("max_tokens") ? QStringLiteral("INCOMPLETE")
                                                            : QStringLiteral("FINISHED");
    if (m.status == QLatin1String("stopped"))
        return QStringLiteral("INCOMPLETE");
    if (m.status == QLatin1String("error")) {
        if (m.errorCode == QLatin1String("CONTEXT_WINDOW_EXCEEDED"))
            return QStringLiteral("CONTEXT_LENGTH_EXCEEDED");
        if (m.errorCode == QLatin1String("TIMEOUT"))
            return QStringLiteral("TIMEOUT");
        return QStringLiteral("FAILED");
    }
    return QStringLiteral("WIP");
}

/**
 * @brief       计算一次回复的上下文 token（输入、缓存与输出之和）
 *
 * @param[in]   {usage} const llm::Usage& 用量
 * @return      整数结果
 * @doxygen_sig_fp 7d84aa1c5bab4203
 */
double context_tokens_of(const llm::Usage &usage)
{
    return static_cast<double>(usage.inputTokens + usage.outputTokens + usage.cacheReadTokens +
                               usage.cacheCreationTokens);
}

/**
 * @brief       返回工具块的类型，兼容未写入 kind 的旧数据
 *
 * @param[in]   {block} const llm::MessageBlock& 服务端工具块
 * @return      字符串结果
 * @doxygen_sig_fp 6edc34effe1fa87c
 */
QString tool_kind_of(const llm::MessageBlock &block)
{
    if (!block.kind.isEmpty())
        return block.kind;
    if (block.name == QLatin1String("deepseek_web_search"))
        return QStringLiteral("search");
    if (block.name == QLatin1String("deepseek_read_url"))
        return QStringLiteral("read_link");
    return QString();
}

/**
 * @brief       根据工具结果返回步骤状态
 *
 * @param[in]   {result} const llm::MessageBlock* 工具结果，未返回时为 nullptr
 * @return      字符串结果
 * @doxygen_sig_fp 599812117147bef4
 */
QString tool_status_of(const llm::MessageBlock *result)
{
    if (!result)
        return QStringLiteral("WIP");
    return result->isError ? QStringLiteral("FAILED") : QStringLiteral("FINISHED");
}

/**
 * @brief       将助手消息中的一次服务端工具调用转换为归档片段
 *
 * @param[in]   {tool} const llm::MessageBlock& 工具调用块
 * @param[in]   {result} const llm::MessageBlock* 对应结果块，可能为 nullptr
 * @param[out]  {fragments} QVector<QJsonObject>* 片段列表
 * @return      none
 * @doxygen_sig_fp 74656727f30f0d5c
 */
void append_tool_fragments(const llm::MessageBlock &tool, const llm::MessageBlock *result,
                           QVector<QJsonObject> *fragments)
{
    const QString kind = tool_kind_of(tool);
    const QString input_url = tool.input.value(QStringLiteral("url")).toString();
    if (kind == QLatin1String("search")) {
        QJsonArray queries = tool.input.value(QStringLiteral("queries")).toArray();
        if (queries.isEmpty() && !tool.input.value(QStringLiteral("query")).toString().isEmpty())
            queries.append(tool.input.value(QStringLiteral("query")).toString());
        QJsonArray items;
        if (result) {
            for (const llm::SearchResult &r : result->results) {
                QJsonObject item;
                item.insert(QStringLiteral("url"), r.url);
                item.insert(QStringLiteral("title"), r.title);
                item.insert(QStringLiteral("snippet"), r.snippet);
                item.insert(QStringLiteral("published_at"), published_of(r.pageAge));
                item.insert(QStringLiteral("site_name"), null_or(r.siteName));
                item.insert(QStringLiteral("site_icon"), null_or(r.siteIcon));
                items.append(item);
            }
        }
        QJsonObject o = fragment_of(QStringLiteral("TOOL_SEARCH"));
        o.insert(QStringLiteral("queries"), queries);
        o.insert(QStringLiteral("status"), tool_status_of(result));
        o.insert(QStringLiteral("results"), items);
        fragments->append(o);
        return;
    }
    if (kind == QLatin1String("read_link")) {
        // 只有成功且带签名的阅读结果才能恢复网页上下文
        if (!result || result->isError || result->resultSignature.trimmed().isEmpty())
            return;
        QJsonObject item;
        const QString url = result->fetch.url.isEmpty() ? input_url : result->fetch.url;
        if (!url.isEmpty())
            item.insert(QStringLiteral("url"), url);
        item.insert(QStringLiteral("title"), null_or(result->fetch.title));
        item.insert(QStringLiteral("signature"), result->resultSignature);
        QJsonObject o = fragment_of(QStringLiteral("READ_LINK"));
        o.insert(QStringLiteral("results"), QJsonArray{item});
        fragments->append(o);
        return;
    }
    if (kind == QLatin1String("open_page")) {
        const QString url = result && !result->fetch.url.isEmpty() ? result->fetch.url : input_url;
        QJsonObject o = fragment_of(QStringLiteral("TOOL_OPEN"));
        o.insert(QStringLiteral("status"), tool_status_of(result));
        o.insert(QStringLiteral("url"), null_or(url));
        o.insert(QStringLiteral("title"), result ? null_or(result->fetch.title) : QJsonValue(QJsonValue::Null));
        o.insert(QStringLiteral("published_at"), QJsonValue(QJsonValue::Null));
        fragments->append(o);
        return;
    }
    if (kind == QLatin1String("find_in_page")) {
        QJsonObject o = fragment_of(QStringLiteral("TOOL_FIND"));
        o.insert(QStringLiteral("status"), tool_status_of(result));
        o.insert(QStringLiteral("pattern"), tool.input.value(QStringLiteral("pattern")).toString());
        fragments->append(o);
    }
}

/**
 * @brief       将用户消息转换为归档片段：先附件（FILE），后提问（REQUEST）
 *
 * @param[in]   {m} const llm::Message& 用户消息
 * @param[in]   {time} const QString& 消息时间（归档格式）
 * @param[in]   {sessionId} const QString& 会话 ID
 * @param[out]  {images} QVector<ImageJob>* 待写入的图片原件
 * @param[out]  {entries} QSet<QString>* 已占用的条目名，防止重复
 * @return      片段数组
 * @doxygen_sig_fp fff23a61b88e5a75
 */
QJsonArray user_fragments(const llm::Message &m, const QString &time, const QString &sessionId,
                          QVector<ImageJob> *images, QSet<QString> *entries)
{
    QJsonArray files;
    for (const llm::MessageAttachment &att : m.attachments) {
        QJsonObject file;
        file.insert(QStringLiteral("id"), att.id);
        file.insert(QStringLiteral("file_name"), att.name);
        file.insert(QStringLiteral("file_size"), static_cast<double>(att.size));
        file.insert(QStringLiteral("token_usage"), QJsonValue(QJsonValue::Null));
        file.insert(QStringLiteral("inserted_at"), time);
        QJsonValue export_path(QJsonValue::Null);
        // 只有本地仍存在的图片原件才写入归档，其余附件仅保留元数据
        if (att.isImage && !att.localPath.isEmpty() && QFileInfo::exists(att.localPath)) {
            const QString entry = image_entry_path(sessionId, att.id, att.name);
            if (!entries->contains(entry)) {
                entries->insert(entry);
                images->append({entry, att.localPath});
            }
            export_path = QJsonValue(entry);
        }
        file.insert(QStringLiteral("export_path"), export_path);
        file.insert(QStringLiteral("is_image"), att.isImage);
        file.insert(QStringLiteral("width"), QJsonValue(QJsonValue::Null));
        file.insert(QStringLiteral("height"), QJsonValue(QJsonValue::Null));
        files.append(file);
    }
    QJsonArray fragments;
    if (!files.isEmpty()) {
        QJsonObject o = fragment_of(QStringLiteral("FILE"));
        o.insert(QStringLiteral("files"), files);
        fragments.append(o);
    }
    QJsonObject request = fragment_of(QStringLiteral("REQUEST"));
    request.insert(QStringLiteral("content"), m.text);
    fragments.append(request);
    return fragments;
}

/**
 * @brief       将助手消息转换为归档片段：相邻正文合并，服务端工具调用转换为步骤片段
 *
 * @param[in]   {m} const llm::Message& 助手消息
 * @return      片段数组
 * @doxygen_sig_fp f9adbd3d70620807
 */
QJsonArray assistant_fragments(const llm::Message &m)
{
    static const QRegularExpression citation_marker(QStringLiteral("\\[citation:\\d+\\]"));
    bool used_web = false;
    QHash<QString, const llm::MessageBlock *> results;
    for (const llm::MessageBlock &b : m.blocks) {
        if (b.type == QLatin1String("server_tool_use"))
            used_web = true;
        if (b.type == QLatin1String("web_search_tool_result") || b.type == QLatin1String("web_fetch_tool_result"))
            results.insert(b.toolUseId, &b);
    }

    QVector<QJsonObject> fragments;
    for (const llm::MessageBlock &b : m.blocks) {
        if (b.type == QLatin1String("text")) {
            QString text = b.text;
            if (used_web)
                text.remove(citation_marker);
            if (!fragments.isEmpty() && fragments.last().value(QStringLiteral("type")).toString() == QLatin1String("RESPONSE")) {
                QJsonObject &last = fragments.last();
                last.insert(QStringLiteral("content"), last.value(QStringLiteral("content")).toString() + text);
            } else {
                QJsonObject o = fragment_of(QStringLiteral("RESPONSE"));
                o.insert(QStringLiteral("content"), text);
                fragments.append(o);
            }
        } else if (b.type == QLatin1String("thinking")) {
            if (b.text.isEmpty())
                continue;
            QJsonObject o = fragment_of(QStringLiteral("THINK"));
            o.insert(QStringLiteral("content"), b.text);
            o.insert(QStringLiteral("elapsed_secs"), QJsonValue(QJsonValue::Null));
            fragments.append(o);
        } else if (b.type == QLatin1String("server_tool_use")) {
            const llm::MessageBlock *result = results.value(b.id, nullptr);
            append_tool_fragments(b, result, &fragments);
        }
    }
    if (!m.errorMessage.isEmpty()) {
        QJsonObject o = fragment_of(QStringLiteral("TEMPLATE_RESPONSE"));
        o.insert(QStringLiteral("content"), m.errorMessage);
        fragments.append(o);
    }

    QJsonArray array;
    for (const QJsonObject &f : fragments)
        array.append(f);
    return array;
}

/**
 * @brief       将一条本地消息转换为归档消息对象
 *
 * @param[in]   {m} const llm::Message& 本地消息
 * @param[in]   {id} int 归档中的消息编号
 * @param[in]   {parentId} int 父消息编号，0 表示根消息
 * @param[in]   {sessionId} const QString& 会话 ID
 * @param[out]  {images} QVector<ImageJob>* 待写入的图片原件
 * @param[out]  {entries} QSet<QString>* 已占用的条目名
 * @return      JSON 对象
 * @doxygen_sig_fp 214dd558d2f9fff4
 */
QJsonObject message_to_archive(const llm::Message &m, int id, int parentId, const QString &sessionId,
                               QVector<ImageJob> *images, QSet<QString> *entries)
{
    const bool user = m.role == QLatin1String("user");
    bool has_thinking = false;
    bool has_search = false;
    for (const llm::MessageBlock &b : m.blocks) {
        if (b.type == QLatin1String("thinking") && !b.text.isEmpty())
            has_thinking = true;
        if (b.type == QLatin1String("server_tool_use") && tool_kind_of(b) == QLatin1String("search"))
            has_search = true;
    }
    const QString time = archive_time(local_time_of(m.createdAt));

    QJsonObject o;
    o.insert(QStringLiteral("id"), id);
    o.insert(QStringLiteral("parent_id"), parentId > 0 ? QJsonValue(parentId) : QJsonValue(QJsonValue::Null));
    o.insert(QStringLiteral("role"), user ? QStringLiteral("USER") : QStringLiteral("ASSISTANT"));
    o.insert(QStringLiteral("status"), user ? QStringLiteral("FINISHED") : archive_reply_status(m));
    o.insert(QStringLiteral("thinking_enabled"), has_thinking);
    o.insert(QStringLiteral("search_enabled"), has_search);
    o.insert(QStringLiteral("accumulated_token_usage"), user ? 0.0 : context_tokens_of(m.usage));
    o.insert(QStringLiteral("inserted_at"), time);
    o.insert(QStringLiteral("fragments"),
             user ? user_fragments(m, time, sessionId, images, entries) : assistant_fragments(m));
    return o;
}

/**
 * @brief       将会话转换为归档会话 JSON，消息按顺序编号并形成单一分支
 *
 * @param[in]   {session} const Session& 会话
 * @param[out]  {images} QVector<ImageJob>* 待写入的图片原件
 * @param[out]  {entries} QSet<QString>* 已占用的条目名
 * @return      JSON 对象
 * @doxygen_sig_fp b9655e484571f496
 */
QJsonObject session_to_archive(const Session &session, QVector<ImageJob> *images, QSet<QString> *entries)
{
    QJsonArray messages;
    for (int i = 0; i < session.messages.size(); ++i) {
        // 消息编号从 1 开始，前一条的编号即为 i
        messages.append(message_to_archive(session.messages.at(i), i + 1, i, session.id, images, entries));
    }

    QJsonObject o;
    o.insert(QStringLiteral("id"), session.id);
    o.insert(QStringLiteral("title"), null_or(session.title));
    o.insert(QStringLiteral("pinned"), false);
    o.insert(QStringLiteral("current_message_id"), messages.size());
    o.insert(QStringLiteral("inserted_at"), archive_time(session.createdAt));
    o.insert(QStringLiteral("updated_at"), archive_time(session.updatedAt));
    o.insert(QStringLiteral("messages"), messages);
    return o;
}

/**
 * @brief       从会话 JSON 生成索引项
 *
 * @param[in]   {session} const QJsonObject& 归档会话 JSON
 * @return      JSON 对象
 * @doxygen_sig_fp 28da6cf4fddbabce
 */
QJsonObject index_entry_of(const QJsonObject &session)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), session.value(QStringLiteral("id")));
    o.insert(QStringLiteral("title"), session.value(QStringLiteral("title")));
    o.insert(QStringLiteral("pinned"), false);
    o.insert(QStringLiteral("message_count"), session.value(QStringLiteral("messages")).toArray().size());
    o.insert(QStringLiteral("inserted_at"), session.value(QStringLiteral("inserted_at")));
    o.insert(QStringLiteral("updated_at"), session.value(QStringLiteral("updated_at")));
    return o;
}

/// 包装 QSaveFile：QZipWriter::close() 会调用设备 close()，此处改为仅 flush，避免触发 QSaveFile::close() 的 qFatal
class ZipSaveFile : public QSaveFile {
public:
    using QSaveFile::QSaveFile;

    /**
     * @brief       仅刷新缓冲不关闭设备（供 QZipWriter::close 调用）
     *
     * @return      none
     * @doxygen_sig_fp 37f38a0ea806e47b
     */
    void close() override { flush(); }
};

/**
 * @brief       以 QSaveFile 原子写出归档 ZIP：manifest → 会话 JSON → 索引 → 图片原件，全部使用 STORE 方式
 *
 * 所有内容先写入 ZipSaveFile 临时文件，writer.close()（仅 flush）校验状态无误后 commit 替换目标文件；
 * 任何一步失败都 cancelWriting 并保留用户原有的同名目标文件。
 * @param[in]   {zipPath} const QString& 目标 ZIP 路径
 * @param[in]   {sessions} const QVector<QPair<QString, QByteArray>>& 会话条目列表
 * @param[in]   {index} const QByteArray& 索引 JSON 字节
 * @param[in]   {images} const QVector<ImageJob>& 待写入的图片原件列表
 * @param[out]  {error} QString* 错误信息输出
 * @return      导出成功返回 true
 * @doxygen_sig_fp ddbbe216abe556f0
 */
bool write_zip(const QString &zipPath, const QVector<QPair<QString, QByteArray>> &sessions,
               const QByteArray &index, const QVector<ImageJob> &images, QString *error)
{
    const QByteArray manifest =
        QJsonDocument(QJsonObject{{QStringLiteral("export_format_version"), kFormatVersion}})
            .toJson(QJsonDocument::Compact);

    ZipSaveFile save_file(zipPath);
    if (!save_file.open(QIODevice::WriteOnly))
        return fail(error, QStringLiteral("导出失败：无法写入 %1").arg(zipPath));

    {
        QZipWriter writer(&save_file);
        if (writer.status() != QZipWriter::NoError) {
            writer.close();
            save_file.cancelWriting();
            return fail(error, QStringLiteral("导出失败：无法写入 %1").arg(zipPath));
        }
        writer.setCompressionPolicy(QZipWriter::NeverCompress);
        writer.addFile(QString::fromLatin1(kManifestPath), manifest);
        for (const auto &session : sessions)
            writer.addFile(session.first, session.second);
        writer.addFile(QString::fromLatin1(kIndexPath), index);

        bool ok = true;
        QString write_error = QStringLiteral("导出失败：写入 ZIP 文件出错");
        for (const ImageJob &job : images) {
            QFile file(job.source);
            if (!file.open(QIODevice::ReadOnly)) {
                write_error = QStringLiteral("导出失败：无法读取图片原件 %1").arg(job.source);
                ok = false;
                break;
            }
            writer.addFile(job.entry, &file);
            if (writer.status() != QZipWriter::NoError) {
                ok = false;
                break;
            }
        }
        // 先关闭 ZIP 写入器并确认状态与底层文件设备均无错误，退出作用域析构后才提交
        writer.close();
        if (!ok || writer.status() != QZipWriter::NoError
            || save_file.error() != QFileDevice::NoError) {
            save_file.cancelWriting();
            return fail(error, write_error);
        }
    }

    if (!save_file.commit()) {
        save_file.cancelWriting();
        return fail(error, QStringLiteral("导出失败：无法写入 %1").arg(zipPath));
    }
    return true;
}

/**
 * @brief       校验归档条目声明的大小上限与 CRC，并读取内容（分配内存前先拦截超大条目）
 *
 * @param[in]   {reader} const QZipReader& ZIP 读取器
 * @param[in]   {files} const QHash<QString, QZipReader::FileInfo>& 条目信息
 * @param[in]   {path} const QString& 条目名
 * @param[in]   {max_size} qint64 允许解压的最大字节数
 * @param[out]  {data} QByteArray* 内容输出
 * @return      大小未超限、条目完整且校验通过时为 true
 * @doxygen_sig_fp 6620d6fc4a64fb1e
 */
bool read_entry(const QZipReader &reader, const QHash<QString, QZipReader::FileInfo> &files, const QString &path,
                qint64 max_size, QByteArray *data)
{
    const auto it = files.constFind(path);
    if (it == files.constEnd() || it->isDir)
        return false;
    if (it->size < 0 || it->size > max_size)
        return false;
    QByteArray content = reader.fileData(path);
    if (content.size() != it->size || crc32_of(content) != it->crc)
        return false;
    *data = content;
    return true;
}

/**
 * @brief       解析归档 JSON 条目
 *
 * @param[in]   {reader} const QZipReader& ZIP 读取器
 * @param[in]   {files} const QHash<QString, QZipReader::FileInfo>& 条目信息
 * @param[in]   {path} const QString& 条目名
 * @param[out]  {doc} QJsonDocument* 解析结果
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp ee907c6da8eb6285
 */
bool read_json_entry(const QZipReader &reader, const QHash<QString, QZipReader::FileInfo> &files,
                     const QString &path, QJsonDocument *doc, QString *error)
{
    QByteArray data;
    if (!read_entry(reader, files, path, kMaxJsonEntrySize, &data))
        return fail(error, kErrIncomplete);
    QJsonParseError parse_error;
    *doc = QJsonDocument::fromJson(data, &parse_error);
    if (parse_error.error != QJsonParseError::NoError)
        return fail(error, kErrInvalidJson);
    return true;
}

/**
 * @brief       按 parent_id 校验消息树，并沿当前消息回溯出线性分支
 *
 * @param[in]   {messages} const QJsonArray& 归档消息数组
 * @param[in]   {currentId} qint64 当前消息编号
 * @param[out]  {chain} QVector<QJsonObject>* 从根到当前消息的分支
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp dd718b474c1c52a6
 */
bool build_chain(const QJsonArray &messages, qint64 currentId, QVector<QJsonObject> *chain, QString *error)
{
    QHash<qint64, QJsonObject> by_id;
    for (const QJsonValue &value : messages) {
        const QJsonObject item = value.toObject();
        qint64 id = 0;
        if (!json_count(item.value(QStringLiteral("id")), &id) || id <= 0)
            return fail(error, kErrIncomplete);
        if (by_id.contains(id))
            return fail(error, kErrInvalidBranches);
        by_id.insert(id, item);
    }

    for (auto it = by_id.constBegin(); it != by_id.constEnd(); ++it) {
        const QString role = it.value().value(QStringLiteral("role")).toString();
        if (role != QLatin1String("USER") && role != QLatin1String("ASSISTANT"))
            return fail(error, kErrIncomplete);
        const QJsonValue parent = it.value().value(QStringLiteral("parent_id"));
        if (parent.isNull()) {
            if (role != QLatin1String("USER"))
                return fail(error, kErrInvalidBranches);
            continue;
        }
        qint64 parent_id = 0;
        // 父消息必须先出现且编号更小，角色必须交替
        if (!json_count(parent, &parent_id) || parent_id >= it.key() || !by_id.contains(parent_id))
            return fail(error, kErrInvalidBranches);
        if (by_id.value(parent_id).value(QStringLiteral("role")).toString() == role)
            return fail(error, kErrInvalidBranches);
    }

    if (currentId == 0) {
        return by_id.isEmpty() ? true : fail(error, kErrIncomplete);
    }
    QVector<QJsonObject> reversed;
    qint64 cursor = currentId;
    while (true) {
        if (!by_id.contains(cursor))
            return fail(error, kErrIncomplete);
        const QJsonObject item = by_id.value(cursor);
        reversed.append(item);
        const QJsonValue parent = item.value(QStringLiteral("parent_id"));
        if (parent.isNull())
            break;
        json_count(parent, &cursor);
    }
    std::reverse(reversed.begin(), reversed.end());
    *chain = reversed;
    return true;
}

/**
 * @brief       将归档附件转换为本地附件，并登记需要还原的图片原件
 *
 * @param[in]   {file} const QJsonObject& 归档 FILE 片段中的一项
 * @param[in]   {sessionId} const QString& 所属会话 ID
 * @param[in]   {entries} const QSet<QString>& 归档中实际存在的条目名
 * @param[in]   {attachmentsDir} const QString& 附件目录
 * @param[out]  {images} QMap<QString, QString>* 本地路径到归档条目名的映射
 * @param[out]  {att} llm::MessageAttachment* 附件输出
 * @return      操作是否成功
 * @doxygen_sig_fp a57833b92305228f
 */
bool attachment_from_archive(const QJsonObject &file, const QString &sessionId, const QSet<QString> &entries,
                             const QString &attachmentsDir, QMap<QString, QString> *images,
                             llm::MessageAttachment *att)
{
    qint64 size = 0;
    att->id = file.value(QStringLiteral("id")).toString();
    att->name = file.value(QStringLiteral("file_name")).toString();
    att->isImage = file.value(QStringLiteral("is_image")).toBool();
    if (!is_safe_segment(att->id) || att->name.isEmpty() || !json_count(file.value(QStringLiteral("file_size")), &size))
        return false;
    att->size = size;
    att->mime = QMimeDatabase().mimeTypeForFile(att->name, QMimeDatabase::MatchExtension).name();

    // 图片原件必须位于本会话的图片目录内，防止路径穿越
    const QString export_path = file.value(QStringLiteral("export_path")).toString();
    const QString prefix = QStringLiteral("chat_sessions/") + sessionId + QStringLiteral("_files/");
    if (att->isImage && !export_path.isEmpty() && export_path.startsWith(prefix) && entries.contains(export_path)) {
        att->localPath = QDir(attachmentsDir).filePath(att->id + QLatin1Char('/') + local_file_name(att->name));
        images->insert(att->localPath, export_path);
    }
    return true;
}

/**
 * @brief       将归档回复状态映射为本地消息状态与错误码
 *
 * @param[in]   {status} const QString& 归档状态
 * @param[out]  {m} llm::Message* 本地消息
 * @return      none
 * @doxygen_sig_fp c50ced5b8664f919
 */
void apply_reply_status(const QString &status, llm::Message *m)
{
    if (status == QLatin1String("FINISHED")) {
        m->status = QStringLiteral("done");
        m->stopReason = QStringLiteral("end_turn");
    } else if (status == QLatin1String("CONTENT_FILTER")) {
        m->status = QStringLiteral("refusal");
        m->stopReason = QStringLiteral("refusal");
    } else if (status == QLatin1String("FAILED") || status == QLatin1String("CONTEXT_LENGTH_EXCEEDED") ||
               status == QLatin1String("TIMEOUT")) {
        m->status = QStringLiteral("error");
        if (status == QLatin1String("CONTEXT_LENGTH_EXCEEDED"))
            m->errorCode = QStringLiteral("CONTEXT_WINDOW_EXCEEDED");
        else if (status == QLatin1String("TIMEOUT"))
            m->errorCode = QStringLiteral("TIMEOUT");
        else
            m->errorCode = QStringLiteral("UNKNOWN");
    } else {
        // INCOMPLETE 与 WIP 都视为未完成的回答，不再续写
        m->status = QStringLiteral("stopped");
        m->stopReason = QStringLiteral("aborted");
    }
}

/**
 * @brief       生成服务端工具调用块
 *
 * @param[in]   {kind} const QString& 步骤类型（search / open_page / read_link / find_in_page）
 * @param[in]   {input} const QJsonObject& 工具输入
 * @return      工具调用块
 * @doxygen_sig_fp 1904541ee15c0c43
 */
llm::MessageBlock tool_use_block(const QString &kind, const QJsonObject &input)
{
    llm::MessageBlock b;
    b.type = QStringLiteral("server_tool_use");
    b.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    b.name = kind == QLatin1String("search") ? QStringLiteral("deepseek_web_search")
                                             : QStringLiteral("deepseek_read_url");
    b.kind = kind;
    b.input = input;
    return b;
}

/**
 * @brief       将归档助手消息片段还原为本地内容块
 *
 * @param[in]   {fragments} const QJsonArray& 片段数组
 * @param[out]  {m} llm::Message* 本地消息
 * @return      none
 * @doxygen_sig_fp a1bb7195ba425b74
 */
void assistant_blocks_from_archive(const QJsonArray &fragments, llm::Message *m)
{
    const QString status = m->status;
    for (const QJsonValue &fv : fragments) {
        const QJsonObject f = fv.toObject();
        const QString type = f.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("RESPONSE")) {
            const QString text = f.value(QStringLiteral("content")).toString();
            if (!m->blocks.isEmpty() && m->blocks.last().type == QLatin1String("text")) {
                m->blocks.last().text += text;
            } else {
                llm::MessageBlock b;
                b.type = QStringLiteral("text");
                b.text = text;
                m->blocks.append(b);
            }
        } else if (type == QLatin1String("THINK")) {
            llm::MessageBlock b;
            b.type = QStringLiteral("thinking");
            b.text = f.value(QStringLiteral("content")).toString();
            m->blocks.append(b);
        } else if (type == QLatin1String("TEMPLATE_RESPONSE")) {
            // 错误与拒绝提示只显示，不参与上下文
            m->errorMessage = f.value(QStringLiteral("content")).toString();
        } else if (type == QLatin1String("TOOL_SEARCH")) {
            QJsonObject input;
            input.insert(QStringLiteral("action"), QStringLiteral("search"));
            input.insert(QStringLiteral("queries"), f.value(QStringLiteral("queries")).toArray());
            const llm::MessageBlock use = tool_use_block(QStringLiteral("search"), input);
            m->blocks.append(use);
            const QString step = f.value(QStringLiteral("status")).toString();
            if (step == QLatin1String("WIP"))
                continue;
            llm::MessageBlock result;
            result.type = QStringLiteral("web_search_tool_result");
            result.toolUseId = use.id;
            result.isError = step == QLatin1String("FAILED");
            for (const QJsonValue &rv : f.value(QStringLiteral("results")).toArray()) {
                const QJsonObject r = rv.toObject();
                llm::SearchResult item;
                item.type = QStringLiteral("web_search_result");
                item.title = r.value(QStringLiteral("title")).toString();
                item.url = r.value(QStringLiteral("url")).toString();
                item.snippet = r.value(QStringLiteral("snippet")).toString();
                item.siteName = r.value(QStringLiteral("site_name")).toString();
                item.siteIcon = r.value(QStringLiteral("site_icon")).toString();
                item.pageAge = r.value(QStringLiteral("published_at")).toString();
                result.results.append(item);
            }
            m->blocks.append(result);
        } else if (type == QLatin1String("TOOL_OPEN")) {
            const QString url = f.value(QStringLiteral("url")).toString();
            QJsonObject input;
            input.insert(QStringLiteral("action"), QStringLiteral("open_page"));
            input.insert(QStringLiteral("url"), url);
            const llm::MessageBlock use = tool_use_block(QStringLiteral("open_page"), input);
            m->blocks.append(use);
            const QString step = f.value(QStringLiteral("status")).toString();
            if (step == QLatin1String("WIP"))
                continue;
            llm::MessageBlock result;
            result.type = QStringLiteral("web_fetch_tool_result");
            result.toolUseId = use.id;
            result.kind = QStringLiteral("open_page");
            result.isError = step == QLatin1String("FAILED");
            result.fetch.url = url;
            result.fetch.title = f.value(QStringLiteral("title")).toString();
            m->blocks.append(result);
        } else if (type == QLatin1String("TOOL_FIND")) {
            QJsonObject input;
            input.insert(QStringLiteral("action"), QStringLiteral("find_in_page"));
            input.insert(QStringLiteral("pattern"), f.value(QStringLiteral("pattern")).toString());
            m->blocks.append(tool_use_block(QStringLiteral("find_in_page"), input));
        } else if (type == QLatin1String("READ_LINK")) {
            for (const QJsonValue &rv : f.value(QStringLiteral("results")).toArray()) {
                const QJsonObject r = rv.toObject();
                const QString url = r.value(QStringLiteral("url")).toString();
                QJsonObject input;
                input.insert(QStringLiteral("action"), QStringLiteral("read_link"));
                input.insert(QStringLiteral("url"), url);
                const llm::MessageBlock use = tool_use_block(QStringLiteral("read_link"), input);
                m->blocks.append(use);
                llm::MessageBlock result;
                result.type = QStringLiteral("web_fetch_tool_result");
                result.toolUseId = use.id;
                result.kind = QStringLiteral("read_link");
                result.resultSignature = r.value(QStringLiteral("signature")).toString();
                result.fetch.url = url;
                result.fetch.title = r.value(QStringLiteral("title")).toString();
                m->blocks.append(result);
            }
        }
    }
    if (status == QLatin1String("error") && m->errorMessage.isEmpty())
        m->errorMessage = QStringLiteral("该回复在导出前未能完成。");
}

/**
 * @brief       将归档消息转换为本地消息
 *
 * @param[in]   {item} const QJsonObject& 归档消息对象
 * @param[in]   {sessionId} const QString& 所属会话 ID
 * @param[in]   {entries} const QSet<QString>& 归档中实际存在的条目名
 * @param[in]   {attachmentsDir} const QString& 附件目录
 * @param[out]  {images} QMap<QString, QString>* 需要还原的图片原件
 * @param[out]  {m} llm::Message* 本地消息输出
 * @return      操作是否成功
 * @doxygen_sig_fp 7a3bba6c130c2bff
 */
bool message_from_archive(const QJsonObject &item, const QString &sessionId, const QSet<QString> &entries,
                          const QString &attachmentsDir, QMap<QString, QString> *images, llm::Message *m)
{
    bool time_ok = false;
    const QDateTime created = parse_archive_time(item.value(QStringLiteral("inserted_at")), &time_ok);
    if (!time_ok)
        return false;
    m->id = SessionStore::new_id();
    m->createdAt = local_iso_of(created);
    const QJsonArray fragments = item.value(QStringLiteral("fragments")).toArray();

    if (item.value(QStringLiteral("role")).toString() == QLatin1String("USER")) {
        m->role = QStringLiteral("user");
        for (const QJsonValue &fv : fragments) {
            const QJsonObject f = fv.toObject();
            const QString type = f.value(QStringLiteral("type")).toString();
            if (type == QLatin1String("REQUEST")) {
                m->text = f.value(QStringLiteral("content")).toString();
            } else if (type == QLatin1String("FILE")) {
                for (const QJsonValue &file : f.value(QStringLiteral("files")).toArray()) {
                    llm::MessageAttachment att;
                    if (!attachment_from_archive(file.toObject(), sessionId, entries, attachmentsDir, images, &att))
                        return false;
                    m->attachments.append(att);
                }
            }
        }
        return true;
    }

    m->role = QStringLiteral("assistant");
    apply_reply_status(item.value(QStringLiteral("status")).toString(), m);
    assistant_blocks_from_archive(fragments, m);
    return true;
}

/**
 * @brief       将归档会话转换为本地会话，只保留当前分支
 *
 * @param[in]   {obj} const QJsonObject& 归档会话 JSON
 * @param[in]   {entries} const QSet<QString>& 归档中实际存在的条目名
 * @param[in]   {attachmentsDir} const QString& 附件目录
 * @param[out]  {images} QMap<QString, QString>* 需要还原的图片原件
 * @param[out]  {session} Session* 会话输出
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp 9cc6d0df28c2c160
 */
bool session_from_archive(const QJsonObject &obj, const QSet<QString> &entries, const QString &attachmentsDir,
                          QMap<QString, QString> *images, Session *session, QString *error)
{
    const QString id = obj.value(QStringLiteral("id")).toString();
    if (!is_safe_segment(id) || !SessionStore::check_safe_id(id))
        return fail(error, kErrIncomplete);
    bool created_ok = false;
    bool updated_ok = false;
    const QDateTime created = parse_archive_time(obj.value(QStringLiteral("inserted_at")), &created_ok);
    const QDateTime updated = parse_archive_time(obj.value(QStringLiteral("updated_at")), &updated_ok);
    const QJsonValue title = obj.value(QStringLiteral("title"));
    if (!created_ok || !updated_ok || (!title.isNull() && !title.isString()) ||
        !obj.value(QStringLiteral("messages")).isArray())
        return fail(error, kErrIncomplete);
    qint64 current_id = 0;
    if (!json_count(obj.value(QStringLiteral("current_message_id")), &current_id))
        return fail(error, kErrIncomplete);

    QVector<QJsonObject> chain;
    if (!build_chain(obj.value(QStringLiteral("messages")).toArray(), current_id, &chain, error))
        return false;

    session->id = id;
    session->title = title.toString();
    session->titleLocked = !session->title.isEmpty();
    session->createdAt = created.toLocalTime();
    session->updatedAt = updated.toLocalTime();
    for (const QJsonObject &item : chain) {
        llm::Message m;
        if (!message_from_archive(item, id, entries, attachmentsDir, images, &m))
            return fail(error, kErrIncomplete);
        session->messages.append(m);
    }
    return true;
}

/**
 * @brief       把归档中的图片原件写入本地附件目录
 *
 * @param[in]   {reader} const QZipReader& ZIP 读取器
 * @param[in]   {files} const QHash<QString, QZipReader::FileInfo>& 条目信息
 * @param[in]   {entry} const QString& 归档条目名
 * @param[in]   {path} const QString& 本地目标路径
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp 351a66a69fa79abe
 */
bool write_image(const QZipReader &reader, const QHash<QString, QZipReader::FileInfo> &files, const QString &entry,
                 const QString &path, QString *error)
{
    QByteArray data;
    if (!read_entry(reader, files, entry, kMaxImageEntrySize, &data))
        return fail(error, kErrInvalidFiles);
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return fail(error, QStringLiteral("导入失败：无法创建附件目录 %1").arg(QFileInfo(path).absolutePath()));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.flush())
        return fail(error, QStringLiteral("导入失败：无法写入附件 %1").arg(path));
    file.close();
    return true;
}

/**
 * @brief       用归档内容替换本地会话与附件：先写入同级暂存目录，全部成功后再备份旧目录并切换，中途失败自动回滚
 *
 * @param[in]   {store} const SessionStore& 会话存储
 * @param[in]   {attachmentsDir} const QString& 附件目录
 * @param[in]   {reader} const QZipReader& ZIP 读取器
 * @param[in]   {files} const QHash<QString, QZipReader::FileInfo>& 条目信息
 * @param[in]   {sessions} const QVector<Session>& 待写入的会话
 * @param[in]   {images} const QMap<QString, QString>& 本地路径到归档条目名的映射
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp 2e3053b230d8905d
 */
bool replace_local_data(const SessionStore &store, const QString &attachmentsDir, const QZipReader &reader,
                        const QHash<QString, QZipReader::FileInfo> &files, const QVector<Session> &sessions,
                        const QMap<QString, QString> &images, QString *error)
{
    const QString sessions_dir = QDir::cleanPath(store.sessions_dir());
    const QString clean_attachments = QDir::cleanPath(attachmentsDir);
    const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    // 暂存目录与正式目录同父目录、同卷，保证后续 rename 原子生效；中断恢复可识别 .new- 与 .bak- 后缀
    const QString sessions_staging = sessions_dir + QStringLiteral(".new-") + token;
    const QString attachments_staging = clean_attachments + QStringLiteral(".new-") + token;
    const QString sessions_backup = sessions_dir + QStringLiteral(".bak-") + token;
    const QString attachments_backup = clean_attachments + QStringLiteral(".bak-") + token;

    QDir dir;
    const QString sessions_parent = QFileInfo(sessions_dir).absolutePath();
    const QString attachments_parent = QFileInfo(clean_attachments).absolutePath();
    if (!dir.mkpath(sessions_parent) || !dir.mkpath(attachments_parent))
        return fail(error, QStringLiteral("导入失败：无法创建数据目录"));

    // 第一阶段：全部新数据写入暂存区，此阶段失败不会触碰任何原目录
    if (!dir.mkpath(sessions_staging) || !dir.mkpath(attachments_staging)) {
        QDir(sessions_staging).removeRecursively();
        QDir(attachments_staging).removeRecursively();
        return fail(error, QStringLiteral("导入失败：无法创建暂存目录"));
    }

    QString write_error;
    bool ok = true;
    for (const Session &session : sessions) {
        if (!store.save_session_to_dir(sessions_staging, session, &write_error)) {
            ok = false;
            break;
        }
    }
    for (auto it = images.constBegin(); ok && it != images.constEnd(); ++it) {
        // 将最终 localPath 映射为暂存附件目录内的相对路径，避免提前写入正式附件目录
        const QString rel = QDir(clean_attachments).relativeFilePath(it.key());
        if (rel.startsWith(QStringLiteral("..")) || QDir::isAbsolutePath(rel)) {
            write_error = kErrInvalidFiles;
            ok = false;
            break;
        }
        const QString staged_path = QDir(attachments_staging).filePath(rel);
        if (!write_image(reader, files, it.value(), staged_path, &write_error))
            ok = false;
    }
    if (!ok) {
        QDir(sessions_staging).removeRecursively();
        QDir(attachments_staging).removeRecursively();
        return fail(error, write_error.isEmpty() ? kErrIncomplete : write_error);
    }

    // 第二阶段：把旧目录改名备份，再把暂存目录改名到正式位置
    const bool sessions_existed = QFileInfo::exists(sessions_dir);
    if (sessions_existed && !dir.rename(sessions_dir, sessions_backup)) {
        QDir(sessions_staging).removeRecursively();
        QDir(attachments_staging).removeRecursively();
        return fail(error, QStringLiteral("导入失败：无法替换本地会话数据"));
    }

    const bool attachments_existed = QFileInfo::exists(clean_attachments);
    if (attachments_existed && !dir.rename(clean_attachments, attachments_backup)) {
        bool rollback_ok = true;
        if (sessions_existed)
            rollback_ok = dir.rename(sessions_backup, sessions_dir);
        QDir(sessions_staging).removeRecursively();
        QDir(attachments_staging).removeRecursively();
        QString msg = QStringLiteral("导入失败：无法替换本地附件数据");
        if (!rollback_ok)
            msg += QStringLiteral("；自动回滚失败，请手动从备份目录恢复：") + sessions_backup;
        return fail(error, msg);
    }

    if (!dir.rename(sessions_staging, sessions_dir)) {
        bool rollback_ok = true;
        if (attachments_existed && !dir.rename(attachments_backup, clean_attachments))
            rollback_ok = false;
        if (sessions_existed && !dir.rename(sessions_backup, sessions_dir))
            rollback_ok = false;
        QDir(sessions_staging).removeRecursively();
        QDir(attachments_staging).removeRecursively();
        QString msg = QStringLiteral("导入失败：无法写入会话目录");
        if (!rollback_ok)
            msg += QStringLiteral("；自动回滚失败，请手动检查备份目录 ") + sessions_backup
                   + QStringLiteral(" 与 ") + attachments_backup;
        return fail(error, msg);
    }

    if (!dir.rename(attachments_staging, clean_attachments)) {
        // 会话目录已切换成功，先移除刚放入的新会话目录再把两个备份改名回去
        QDir(sessions_dir).removeRecursively();
        bool rollback_ok = true;
        if (sessions_existed && !dir.rename(sessions_backup, sessions_dir))
            rollback_ok = false;
        if (attachments_existed && !dir.rename(attachments_backup, clean_attachments))
            rollback_ok = false;
        QDir(sessions_staging).removeRecursively();
        QDir(attachments_staging).removeRecursively();
        QString msg = QStringLiteral("导入失败：无法写入附件目录");
        if (!rollback_ok)
            msg += QStringLiteral("；自动回滚失败，请手动从备份目录恢复：") + sessions_backup
                   + QStringLiteral(" 与 ") + attachments_backup;
        return fail(error, msg);
    }

    // 全部切换成功：清理旧备份；清理失败不影响导入结果，原目录已存在时恢复逻辑也不会误用残留备份
    QDir(sessions_backup).removeRecursively();
    QDir(attachments_backup).removeRecursively();
    return true;
}

} // namespace

/**
 * @brief       将全部会话及本地图片原件导出为 ZIP 文件
 *
 * @param[in]   {store} const SessionStore& 会话存储
 * @param[in]   {zipPath} const QString& 目标 ZIP 路径
 * @param[out]  {error} QString* 错误信息输出
 * @return      导出成功返回 true
 * @doxygen_sig_fp bd2514b072b92450
 */
bool HistoryArchive::export_to_file(const SessionStore &store, const QString &zipPath, QString *error)
{
    QVector<QPair<QString, QByteArray>> sessions;
    QVector<ImageJob> images;
    QSet<QString> entries;
    QJsonArray index;
    for (const SessionMeta &meta : store.list_sessions()) {
        Session session;
        QString load_error;
        if (!store.load_session(meta.id, &session, &load_error))
            return fail(error, QStringLiteral("导出失败：%1").arg(load_error));
        const QJsonObject data = session_to_archive(session, &images, &entries);
        sessions.append({QStringLiteral("chat_sessions/%1.json").arg(session.id),
                         QJsonDocument(data).toJson(QJsonDocument::Compact)});
        index.append(index_entry_of(data));
    }
    const QByteArray index_bytes = QJsonDocument(index).toJson(QJsonDocument::Compact);
    // write_zip 内部使用 QSaveFile 原子提交，失败时原目标文件保持原样，此处绝不可删除目标文件
    return write_zip(zipPath, sessions, index_bytes, images, error);
}

/**
 * @brief       校验 ZIP 内容后用其中的会话与图片替换全部本地数据，失败时保留原有数据
 *
 * @param[in]   {store} const SessionStore& 会话存储
 * @param[in]   {attachmentsDir} const QString& 附件目录
 * @param[in]   {zipPath} const QString& 源 ZIP 路径
 * @param[out]  {count} int* 导入的会话数量输出
 * @param[out]  {error} QString* 错误信息输出
 * @return      导入成功返回 true
 * @doxygen_sig_fp 43ed3951c71e66c9
 */
bool HistoryArchive::import_from_file(const SessionStore &store, const QString &attachmentsDir, const QString &zipPath,
                                      int *count, QString *error)
{
    if (!QFileInfo::exists(zipPath))
        return fail(error, QStringLiteral("导入失败：无法读取文件 %1").arg(zipPath));
    const QZipReader reader(zipPath);
    if (reader.status() != QZipReader::NoError)
        return fail(error, kErrUnrecognized);
    const QList<QZipReader::FileInfo> infos = reader.fileInfoList();
    if (infos.isEmpty() || infos.first().filePath != QLatin1String(kManifestPath))
        return fail(error, kErrUnrecognized);

    QHash<QString, QZipReader::FileInfo> files;
    QSet<QString> entries;
    for (const QZipReader::FileInfo &info : infos) {
        if (info.isDir)
            continue;
        if (!is_safe_entry(info.filePath) || files.contains(info.filePath))
            return fail(error, kErrIncomplete);
        files.insert(info.filePath, info);
        entries.insert(info.filePath);
    }

    QJsonDocument manifest_doc;
    if (!read_json_entry(reader, files, QLatin1String(kManifestPath), &manifest_doc, error))
        return false;
    const QJsonValue version = manifest_doc.object().value(QStringLiteral("export_format_version"));
    if (version.isDouble() && version.toDouble() > kFormatVersion)
        return fail(error, kErrNewerVersion);
    qint64 version_number = 0;
    if (!json_count(version, &version_number) || version_number != kFormatVersion)
        return fail(error, kErrInvalidVersion);

    QJsonDocument index_doc;
    if (!read_json_entry(reader, files, QLatin1String(kIndexPath), &index_doc, error))
        return false;
    if (!index_doc.isArray())
        return fail(error, kErrIncomplete);

    // 会话 JSON 必须与条目名中的 ID 一致，且不能重复
    QHash<QString, QJsonObject> session_objects;
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        QString id;
        if (!session_path_id(it.key(), &id))
            continue;
        QJsonDocument doc;
        if (!read_json_entry(reader, files, it.key(), &doc, error))
            return false;
        if (!SessionStore::check_safe_id(id) || !is_safe_segment(id)
            || !doc.isObject() || doc.object().value(QStringLiteral("id")).toString() != id
            || session_objects.contains(id))
            return fail(error, kErrIncomplete);
        session_objects.insert(id, doc.object());
    }

    // 索引必须与会话文件一一对应
    QSet<QString> listed;
    for (const QJsonValue &value : index_doc.array()) {
        const QString id = value.toObject().value(QStringLiteral("id")).toString();
        if (!session_objects.contains(id) || listed.contains(id))
            return fail(error, kErrIncomplete);
        listed.insert(id);
    }
    if (listed.size() != session_objects.size())
        return fail(error, kErrIncomplete);

    // 除 manifest、索引、user.json、会话与所属会话的图片外，其他条目一律拒绝
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        const QString &path = it.key();
        QString id;
        QString owner;
        if (path == QLatin1String(kManifestPath) || path == QLatin1String(kIndexPath) ||
            path == QLatin1String(kUserPath) || session_path_id(path, &id))
            continue;
        if (image_owner_of(path, &owner) && session_objects.contains(owner))
            continue;
        return fail(error, kErrIncomplete);
    }

    QVector<Session> sessions;
    QMap<QString, QString> images;
    for (const QJsonValue &value : index_doc.array()) {
        const QString id = value.toObject().value(QStringLiteral("id")).toString();
        Session session;
        if (!session_from_archive(session_objects.value(id), entries, attachmentsDir, &images, &session, error))
            return false;
        sessions.append(session);
    }

    // 未被引用的条目不会被写出（replace_local_data 只遍历 images 映射），自然也不会解压入内存，直接跳过；
    // 与 chat-demo importArchive.ts 的 skipEntry 行为一致，兼容官方导出中非当前分支或未引用原件。
    QSet<QString> referenced_images;
    for (auto it = images.constBegin(); it != images.constEnd(); ++it)
        referenced_images.insert(it.value());

    qint64 total_image_bytes = 0;
    for (auto it = files.constBegin(); it != files.constEnd(); ++it) {
        if (!referenced_images.contains(it.key()))
            continue;
        if (it.value().size < 0 || it.value().size > kMaxImageEntrySize)
            return fail(error, kErrInvalidFiles);
        total_image_bytes += it.value().size;
        if (total_image_bytes > kMaxTotalImageBytes)
            return fail(error, kErrInvalidFiles);
    }

    if (!replace_local_data(store, attachmentsDir, reader, files, sessions, images, error))
        return false;
    if (count)
        *count = sessions.size();
    return true;
}
