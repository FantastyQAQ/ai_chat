/**
 * @file        session_store.cpp
 * @brief       会话持久化实现：JSON 原子读写与摘要生成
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
#include "session_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

#include <algorithm>

namespace {

using namespace llm;

/**
 * @brief       将时间格式化为 ISO 字符串
 *
 * @param[in]   {dt} const QDateTime& 日期时间
 * @return      字符串结果
 * @doxygen_sig_fp 475be2d5c067f1ce
 */
QString iso_string(const QDateTime &dt)
{
    return dt.toString(Qt::ISODateWithMs);
}

/**
 * @brief       从 JSON 值解析时间
 *
 * @param[in]   {v} const QJsonValue& JSON 值
 * @return      时间对象
 * @doxygen_sig_fp 71ff432e401d4e2f
 */
QDateTime parse_datetime(const QJsonValue &v)
{
    const QDateTime dt = QDateTime::fromString(v.toString(), Qt::ISODateWithMs);
    if (dt.isValid())
        return dt;
    return QDateTime::fromString(v.toString(), Qt::ISODate);
}

/**
 * @brief       将引用对象序列化为 JSON
 *
 * @param[in]   {c} const Citation& 引用对象
 * @return      JSON 对象
 * @doxygen_sig_fp 9e8047cc945e7ee1
 */
QJsonObject citation_to_json(const Citation &c)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), c.type);
    o.insert(QStringLiteral("url"), c.url);
    o.insert(QStringLiteral("title"), c.title);
    o.insert(QStringLiteral("cited_text"), c.citedText);
    o.insert(QStringLiteral("site_name"), c.siteName);
    o.insert(QStringLiteral("snippet"), c.snippet);
    o.insert(QStringLiteral("page_age"), c.pageAge);
    return o;
}

/**
 * @brief       从 JSON 反序列化引用对象
 *
 * @param[in]   {o} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp bac674cef937f24d
 */
Citation citation_from_json(const QJsonObject &o)
{
    Citation c;
    c.type = o.value(QStringLiteral("type")).toString();
    c.url = o.value(QStringLiteral("url")).toString();
    c.title = o.value(QStringLiteral("title")).toString();
    c.citedText = o.value(QStringLiteral("cited_text")).toString();
    c.siteName = o.value(QStringLiteral("site_name")).toString();
    c.snippet = o.value(QStringLiteral("snippet")).toString();
    c.pageAge = o.value(QStringLiteral("page_age")).toString();
    return c;
}

/**
 * @brief       将内容块序列化为 JSON
 *
 * @param[in]   {b} const MessageBlock& 内容块
 * @return      JSON 对象
 * @doxygen_sig_fp 5e2294e199ddcd27
 */
QJsonObject block_to_json(const MessageBlock &b)
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), b.type);
    if (!b.text.isEmpty())
        o.insert(QStringLiteral("text"), b.text);
    if (!b.signature.isEmpty())
        o.insert(QStringLiteral("signature"), b.signature);
    if (!b.citations.isEmpty()) {
        QJsonArray arr;
        for (const Citation &c : b.citations)
            arr.append(citation_to_json(c));
        o.insert(QStringLiteral("citations"), arr);
    }
    if (!b.id.isEmpty())
        o.insert(QStringLiteral("id"), b.id);
    if (!b.name.isEmpty())
        o.insert(QStringLiteral("name"), b.name);
    if (!b.input.isEmpty())
        o.insert(QStringLiteral("input"), b.input);
    if (!b.kind.isEmpty())
        o.insert(QStringLiteral("kind"), b.kind);
    if (!b.toolUseId.isEmpty())
        o.insert(QStringLiteral("tool_use_id"), b.toolUseId);
    if (b.isError) {
        o.insert(QStringLiteral("is_error"), true);
        o.insert(QStringLiteral("error_code"), b.errorCode);
        o.insert(QStringLiteral("error_message"), b.errorMessage);
    }
    if (!b.results.isEmpty()) {
        QJsonArray arr;
        for (const SearchResult &r : b.results) {
            QJsonObject ro;
            ro.insert(QStringLiteral("type"), r.type);
            ro.insert(QStringLiteral("title"), r.title);
            ro.insert(QStringLiteral("url"), r.url);
            ro.insert(QStringLiteral("snippet"), r.snippet);
            ro.insert(QStringLiteral("site_name"), r.siteName);
            ro.insert(QStringLiteral("site_icon"), r.siteIcon);
            ro.insert(QStringLiteral("page_age"), r.pageAge);
            arr.append(ro);
        }
        o.insert(QStringLiteral("results"), arr);
    }
    if (!b.fetch.url.isEmpty() || !b.fetch.title.isEmpty() || !b.fetch.text.isEmpty()
        || !b.fetch.publishedAt.isEmpty()) {
        QJsonObject fo;
        fo.insert(QStringLiteral("url"), b.fetch.url);
        fo.insert(QStringLiteral("title"), b.fetch.title);
        fo.insert(QStringLiteral("text"), b.fetch.text);
        fo.insert(QStringLiteral("published_at"), b.fetch.publishedAt);
        fo.insert(QStringLiteral("media_type"), b.fetch.mediaType);
        o.insert(QStringLiteral("fetch"), fo);
    }
    if (!b.resultSignature.isEmpty())
        o.insert(QStringLiteral("result_signature"), b.resultSignature);
    if (!b.raw.isEmpty())
        o.insert(QStringLiteral("raw"), b.raw);
    return o;
}

/**
 * @brief       从 JSON 反序列化内容块
 *
 * @param[in]   {o} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp 4fddf656e81019f4
 */
MessageBlock block_from_json(const QJsonObject &o)
{
    MessageBlock b;
    b.type = o.value(QStringLiteral("type")).toString();
    b.text = o.value(QStringLiteral("text")).toString();
    b.signature = o.value(QStringLiteral("signature")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("citations")).toArray())
        b.citations.append(citation_from_json(v.toObject()));
    b.id = o.value(QStringLiteral("id")).toString();
    b.name = o.value(QStringLiteral("name")).toString();
    b.input = o.value(QStringLiteral("input")).toObject();
    b.kind = o.value(QStringLiteral("kind")).toString();
    b.toolUseId = o.value(QStringLiteral("tool_use_id")).toString();
    b.isError = o.value(QStringLiteral("is_error")).toBool(false);
    b.errorCode = o.value(QStringLiteral("error_code")).toString();
    b.errorMessage = o.value(QStringLiteral("error_message")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("results")).toArray()) {
        const QJsonObject ro = v.toObject();
        SearchResult r;
        r.type = ro.value(QStringLiteral("type")).toString();
        r.title = ro.value(QStringLiteral("title")).toString();
        r.url = ro.value(QStringLiteral("url")).toString();
        r.snippet = ro.value(QStringLiteral("snippet")).toString();
        r.siteName = ro.value(QStringLiteral("site_name")).toString();
        r.siteIcon = ro.value(QStringLiteral("site_icon")).toString();
        r.pageAge = ro.value(QStringLiteral("page_age")).toString();
        b.results.append(r);
    }
    const QJsonObject fo = o.value(QStringLiteral("fetch")).toObject();
    if (!fo.isEmpty()) {
        b.fetch.url = fo.value(QStringLiteral("url")).toString();
        b.fetch.title = fo.value(QStringLiteral("title")).toString();
        b.fetch.text = fo.value(QStringLiteral("text")).toString();
        b.fetch.publishedAt = fo.value(QStringLiteral("published_at")).toString();
        b.fetch.mediaType = fo.value(QStringLiteral("media_type")).toString();
    }
    b.resultSignature = o.value(QStringLiteral("result_signature")).toString();
    b.raw = o.value(QStringLiteral("raw")).toObject();
    return b;
}

/**
 * @brief       将用量对象序列化为 JSON
 *
 * @param[in]   {u} const Usage& Token 用量
 * @return      JSON 对象
 * @doxygen_sig_fp 453bc43d4c99edef
 */
QJsonObject usage_to_json(const Usage &u)
{
    QJsonObject o;
    o.insert(QStringLiteral("input_tokens"), static_cast<double>(u.inputTokens));
    o.insert(QStringLiteral("output_tokens"), static_cast<double>(u.outputTokens));
    o.insert(QStringLiteral("cache_read_input_tokens"), static_cast<double>(u.cacheReadTokens));
    o.insert(QStringLiteral("cache_creation_input_tokens"), static_cast<double>(u.cacheCreationTokens));
    if (!u.raw.isEmpty())
        o.insert(QStringLiteral("raw"), u.raw);
    return o;
}

/**
 * @brief       从 JSON 反序列化用量对象
 *
 * @param[in]   {o} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp 789589b2748fab11
 */
Usage usage_from_json(const QJsonObject &o)
{
    Usage u;
    u.inputTokens = static_cast<qint64>(o.value(QStringLiteral("input_tokens")).toDouble());
    u.outputTokens = static_cast<qint64>(o.value(QStringLiteral("output_tokens")).toDouble());
    u.cacheReadTokens = static_cast<qint64>(o.value(QStringLiteral("cache_read_input_tokens")).toDouble());
    u.cacheCreationTokens = static_cast<qint64>(o.value(QStringLiteral("cache_creation_input_tokens")).toDouble());
    u.raw = o.value(QStringLiteral("raw")).toObject();
    return u;
}

/**
 * @brief       将附件元信息序列化为 JSON
 *
 * @param[in]   {a} const MessageAttachment& 消息附件
 * @return      JSON 对象
 * @doxygen_sig_fp 796cebccbbce0c66
 */
QJsonObject attachment_to_json(const MessageAttachment &a)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), a.id);
    o.insert(QStringLiteral("name"), a.name);
    o.insert(QStringLiteral("size"), static_cast<double>(a.size));
    o.insert(QStringLiteral("mime"), a.mime);
    o.insert(QStringLiteral("isImage"), a.isImage);
    o.insert(QStringLiteral("serverId"), a.serverId);
    o.insert(QStringLiteral("localPath"), a.localPath);
    return o;
}

/**
 * @brief       从 JSON 反序列化附件元信息
 *
 * @param[in]   {o} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp 7ebd82dfece89870
 */
MessageAttachment attachment_from_json(const QJsonObject &o)
{
    MessageAttachment a;
    a.id = o.value(QStringLiteral("id")).toString();
    a.name = o.value(QStringLiteral("name")).toString();
    a.size = static_cast<qint64>(o.value(QStringLiteral("size")).toDouble());
    a.mime = o.value(QStringLiteral("mime")).toString();
    a.isImage = o.value(QStringLiteral("isImage")).toBool();
    a.serverId = o.value(QStringLiteral("serverId")).toString();
    a.localPath = o.value(QStringLiteral("localPath")).toString();
    a.uploadState = a.serverId.isEmpty() ? QStringLiteral("pending") : QStringLiteral("uploaded");
    return a;
}

/**
 * @brief       将消息对象序列化为 JSON
 *
 * @param[in]   {m} const Message& 消息对象
 * @return      JSON 对象
 * @doxygen_sig_fp 7180ccb1dd7014f8
 */
QJsonObject message_to_json(const Message &m)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), m.id);
    o.insert(QStringLiteral("role"), m.role);
    if (!m.text.isEmpty())
        o.insert(QStringLiteral("text"), m.text);
    if (!m.attachments.isEmpty()) {
        QJsonArray arr;
        for (const MessageAttachment &a : m.attachments)
            arr.append(attachment_to_json(a));
        o.insert(QStringLiteral("attachments"), arr);
    }
    if (!m.blocks.isEmpty()) {
        QJsonArray arr;
        for (const MessageBlock &b : m.blocks)
            arr.append(block_to_json(b));
        o.insert(QStringLiteral("blocks"), arr);
    }
    o.insert(QStringLiteral("status"), m.status);
    if (!m.stopReason.isEmpty())
        o.insert(QStringLiteral("stopReason"), m.stopReason);
    if (!m.errorCode.isEmpty())
        o.insert(QStringLiteral("errorCode"), m.errorCode);
    if (!m.errorMessage.isEmpty())
        o.insert(QStringLiteral("errorMessage"), m.errorMessage);
    if (m.errorRetryable)
        o.insert(QStringLiteral("errorRetryable"), true);
    if (m.usage.inputTokens > 0 || m.usage.outputTokens > 0 || !m.usage.raw.isEmpty())
        o.insert(QStringLiteral("usage"), usage_to_json(m.usage));
    o.insert(QStringLiteral("createdAt"), m.createdAt);
    if (!m.latestReminder.isEmpty())
        o.insert(QStringLiteral("latestReminder"), m.latestReminder);
    if (m.llmMs > 0 || m.toolMs > 0 || m.firstTokenDelayMs >= 0 || m.decodeMs > 0 || m.decodeTokens > 0) {
        QJsonObject stats;
        stats.insert(QStringLiteral("llmMs"), static_cast<double>(m.llmMs));
        stats.insert(QStringLiteral("toolMs"), static_cast<double>(m.toolMs));
        if (m.firstTokenDelayMs >= 0)
            stats.insert(QStringLiteral("firstTokenDelayMs"), static_cast<double>(m.firstTokenDelayMs));
        stats.insert(QStringLiteral("decodeMs"), static_cast<double>(m.decodeMs));
        stats.insert(QStringLiteral("decodeTokens"), static_cast<double>(m.decodeTokens));
        o.insert(QStringLiteral("stats"), stats);
    }
    return o;
}

/**
 * @brief       从 JSON 反序列化消息对象
 *
 * @param[in]   {o} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp 746a5525eef22b3a
 */
Message message_from_json(const QJsonObject &o)
{
    Message m;
    m.id = o.value(QStringLiteral("id")).toString();
    m.role = o.value(QStringLiteral("role")).toString();
    m.text = o.value(QStringLiteral("text")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("attachments")).toArray())
        m.attachments.append(attachment_from_json(v.toObject()));
    for (const QJsonValue &v : o.value(QStringLiteral("blocks")).toArray())
        m.blocks.append(block_from_json(v.toObject()));
    m.status = o.value(QStringLiteral("status")).toString();
    m.stopReason = o.value(QStringLiteral("stopReason")).toString();
    m.errorCode = o.value(QStringLiteral("errorCode")).toString();
    m.errorMessage = o.value(QStringLiteral("errorMessage")).toString();
    m.errorRetryable = o.value(QStringLiteral("errorRetryable")).toBool(false);
    m.usage = usage_from_json(o.value(QStringLiteral("usage")).toObject());
    m.createdAt = o.value(QStringLiteral("createdAt")).toString();
    m.latestReminder = o.value(QStringLiteral("latestReminder")).toString();
    const QJsonObject stats = o.value(QStringLiteral("stats")).toObject();
    if (!stats.isEmpty()) {
        m.llmMs = static_cast<qint64>(stats.value(QStringLiteral("llmMs")).toDouble());
        m.toolMs = static_cast<qint64>(stats.value(QStringLiteral("toolMs")).toDouble());
        if (stats.contains(QStringLiteral("firstTokenDelayMs")))
            m.firstTokenDelayMs =
                static_cast<qint64>(stats.value(QStringLiteral("firstTokenDelayMs")).toDouble());
        m.decodeMs = static_cast<qint64>(stats.value(QStringLiteral("decodeMs")).toDouble());
        m.decodeTokens = static_cast<qint64>(stats.value(QStringLiteral("decodeTokens")).toDouble());
    }
    return m;
}

} // namespace

/**
 * @brief       构造会话存储对象
 *
 * @param[in]   {dataDir} const QString& 数据目录
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp e7440b9e68832aab
 */
SessionStore::SessionStore(const QString &dataDir)
    : m_data_dir(dataDir)
{
    recover_interrupted_backups();
}

/**
 * @brief       获取并创建会话存储目录
 *
 * @return      字符串结果
 * @doxygen_sig_fp b33348656c8b3df2
 */
QString SessionStore::sessions_dir() const
{
    return QDir(m_data_dir).filePath(QStringLiteral("sessions"));
}

/**
 * @brief       返回指定会话的 JSON 文件路径
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      字符串结果
 * @doxygen_sig_fp aa758d64d03ec50a
 */
QString SessionStore::session_path(const QString &id) const
{
    return QDir(sessions_dir()).filePath(id + QStringLiteral(".json"));
}

/**
 * @brief       生成新的实体 ID
 *
 * @return      字符串结果
 * @doxygen_sig_fp 4d75a7b7e043935d
 */
QString SessionStore::new_id()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

/**
 * @brief       返回新会话的默认标题
 *
 * @return      字符串结果
 * @doxygen_sig_fp 374ff015be770ca7
 */
QString SessionStore::default_title()
{
    return QStringLiteral("新对话");
}

/**
 * @brief       创建并保存一个新会话
 *
 * @return      会话对象
 * @doxygen_sig_fp 74d246c6376473a9
 */
Session SessionStore::create_session() const
{
    Session s;
    s.id = new_id();
    s.title = QString();
    s.createdAt = QDateTime::currentDateTime();
    s.updatedAt = s.createdAt;
    return s;
}

/**
 * @brief       列出全部会话摘要并按时间排序
 *
 * @return      会话摘要列表
 * @doxygen_sig_fp bbfe495f7fc5f52e
 */
QVector<SessionMeta> SessionStore::list_sessions() const
{
    QVector<SessionMeta> result;
    QDir dir(sessions_dir());
    if (!dir.exists())
        return result;
    const QFileInfoList files = dir.entryInfoList(QStringList() << QStringLiteral("*.json"), QDir::Files);
    for (const QFileInfo &fi : files) {
        // 以文件名作为可信 ID 来源，非法文件名或内部 id 不一致的文件直接跳过
        const QString file_id = fi.completeBaseName();
        if (!check_safe_id(file_id))
            continue;
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        f.close();
        if (!doc.isObject())
            continue;
        const QJsonObject o = doc.object();
        const QString json_id = o.value(QStringLiteral("id")).toString();
        if (!json_id.isEmpty() && json_id != file_id)
            continue;
        SessionMeta meta;
        meta.id = file_id;
        meta.title = o.value(QStringLiteral("title")).toString();
        meta.createdAt = parse_datetime(o.value(QStringLiteral("createdAt")));
        meta.updatedAt = parse_datetime(o.value(QStringLiteral("updatedAt")));
        if (!meta.updatedAt.isValid())
            meta.updatedAt = fi.lastModified();
        meta.messageCount = o.value(QStringLiteral("messages")).toArray().size();
        meta.pinned = o.value(QStringLiteral("pinned")).toBool(false);
        result.append(meta);
    }
    std::sort(result.begin(), result.end(), [](const SessionMeta &a, const SessionMeta &b) {
        if (a.pinned != b.pinned)
            return a.pinned;
        if (a.updatedAt != b.updatedAt)
            return a.updatedAt > b.updatedAt;
        return a.id < b.id;
    });
    return result;
}

/**
 * @brief       读取指定会话 JSON 文件
 *
 * @param[in]   {id} const QString& 对象标识
 * @param[out]  {out} Session* 输出结果
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp e14879d32d366739
 */
bool SessionStore::load_session(const QString &id, Session *out, QString *error) const
{
    if (!check_safe_id(id)) {
        if (error)
            *error = QStringLiteral("会话 ID 不合法");
        return false;
    }
    QFile f(session_path(id));
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("无法打开会话文件");
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    f.close();
    if (!doc.isObject()) {
        if (error)
            *error = QStringLiteral("会话文件格式错误");
        return false;
    }
    const QJsonObject o = doc.object();
    Session s;
    // 强制以请求的安全 ID 为准，避免后续保存时因内部 id 不一致写出到其它路径
    s.id = id;
    s.title = o.value(QStringLiteral("title")).toString();
    s.createdAt = parse_datetime(o.value(QStringLiteral("createdAt")));
    s.updatedAt = parse_datetime(o.value(QStringLiteral("updatedAt")));
    s.titleLocked = o.value(QStringLiteral("titleLocked")).toBool(false);
    s.pinned = o.value(QStringLiteral("pinned")).toBool(false);
    for (const QJsonValue &v : o.value(QStringLiteral("messages")).toArray())
        s.messages.append(message_from_json(v.toObject()));
    if (!s.createdAt.isValid())
        s.createdAt = QDateTime::currentDateTime();
    if (!s.updatedAt.isValid())
        s.updatedAt = s.createdAt;
    if (out)
        *out = s;
    return true;
}

/**
 * @brief       原子保存会话 JSON 文件
 *
 * @param[in]   {session} const Session& 会话对象
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp 36f4a35417e8e8e8
 */
bool SessionStore::save_session(const Session &session, QString *error) const
{
    return save_session_to_dir(sessions_dir(), session, error);
}

/**
 * @brief       将指定会话原子写入到给定目录（用于导入暂存区）
 * @param[in]   {dir} const QString& 目标目录
 * @param[in]   {session} const Session& 会话对象
 * @param[out]  {error} QString* 错误信息输出
 * @return      写入成功返回 true
 * @doxygen_sig_fp 8f39fba219814b93
 */
bool SessionStore::save_session_to_dir(const QString &dir, const Session &session, QString *error) const
{
    if (!check_safe_id(session.id) || dir.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("会话 ID 不合法");
        return false;
    }
    if (!QDir().mkpath(dir)) {
        if (error)
            *error = QStringLiteral("无法创建会话目录");
        return false;
    }
    QJsonObject o;
    o.insert(QStringLiteral("id"), session.id);
    o.insert(QStringLiteral("title"), session.title);
    o.insert(QStringLiteral("createdAt"), iso_string(session.createdAt));
    o.insert(QStringLiteral("updatedAt"), iso_string(session.updatedAt));
    o.insert(QStringLiteral("titleLocked"), session.titleLocked);
    o.insert(QStringLiteral("pinned"), session.pinned);
    QJsonArray msgs;
    for (const Message &m : session.messages)
        msgs.append(message_to_json(m));
    o.insert(QStringLiteral("messages"), msgs);

    QSaveFile file(QDir(dir).filePath(session.id + QStringLiteral(".json")));
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray data = QJsonDocument(o).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        if (error)
            *error = file.errorString();
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

/**
 * @brief       删除指定会话及本地文件
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      操作是否成功
 * @doxygen_sig_fp 675819068e0d62a5
 */
bool SessionStore::delete_session(const QString &id) const
{
    if (!check_safe_id(id))
        return false;
    QFile f(session_path(id));
    if (!f.exists())
        return true;
    return f.remove();
}

/**
 * @brief       校验会话 ID 是否可安全用作文件名
 * @param[in]   {id} const QString& 会话 ID
 * @return      ID 安全可用返回 true
 * @doxygen_sig_fp 0fd8692ea0aa7abd
 */
bool SessionStore::check_safe_id(const QString &id)
{
    if (id.isEmpty() || id.size() > 128)
        return false;
    if (id == QLatin1String(".") || id == QLatin1String(".."))
        return false;
    if (id.contains(QLatin1String("..")))
        return false;
    return !id.contains(QLatin1Char('/')) && !id.contains(QLatin1Char('\\'))
           && !id.contains(QLatin1Char(':'));
}

/**
 * @brief       恢复中断导入遗留的孤儿备份目录并清理孤儿暂存目录
 *
 * 扫描数据目录下 sessions 与 attachments 的同名前缀目录：
 * 原目录不存在时将 .bak-<token> 改名恢复；原目录已存在时保守保留备份不删除；
 * .new-<token> 暂存目录尚未切换为正式目录，可直接安全删除。
 * @return      none
 * @doxygen_sig_fp ad67dda100eff9f2
 */
void SessionStore::recover_interrupted_backups() const
{
    QDir parent(m_data_dir);
    if (m_data_dir.trimmed().isEmpty() || !parent.exists())
        return;
    const QString root = QDir::cleanPath(parent.absolutePath());
    const QStringList bases = {QStringLiteral("sessions"), QStringLiteral("attachments")};
    for (const QString &base : bases) {
        const QString target = QDir(root).filePath(base);
        const QStringList new_filters{base + QStringLiteral(".new-*")};
        const QFileInfoList staged = parent.entryInfoList(new_filters, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : staged)
            QDir(fi.absoluteFilePath()).removeRecursively();

        if (QFileInfo::exists(target))
            continue;
        const QStringList bak_filters{base + QStringLiteral(".bak-*")};
        const QFileInfoList backups = parent.entryInfoList(bak_filters, QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &fi : backups) {
            if (QDir().rename(fi.absoluteFilePath(), target))
                break;
        }
    }
}

/**
 * @brief       生成会话摘要预览文本
 *
 * @param[in]   {session} const Session& 会话对象
 * @return      字符串结果
 * @doxygen_sig_fp 806740fdffa37c45
 */
QString SessionStore::make_preview(const Session &session)
{
    for (int i = session.messages.size() - 1; i >= 0; --i) {
        const llm::Message &m = session.messages.at(i);
        if (m.role == QLatin1String("user") && !m.text.isEmpty())
            return m.text.left(60).simplified();
        if (m.role == QLatin1String("assistant")) {
            for (const auto &b : m.blocks) {
                if (b.type == QLatin1String("text") && !b.text.isEmpty())
                    return b.text.left(60).simplified();
            }
        }
    }
    return QString();
}