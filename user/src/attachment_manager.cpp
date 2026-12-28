/**
 * @file        attachment_manager.cpp
 * @brief       附件管理器实现：校验、本地保存、上传队列与失效重传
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
#include "attachment_manager.h"

#include "app_info.h"
#include "llm/deepseek_adapter.h"
#include "llm/llm_error.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <algorithm>

namespace {

const qint64 kMb = 1024LL * 1024LL;
const qint64 kSmallLimit = 32LL * kMb;
const qint64 kLargeLimit = 64LL * kMb;
const int kMaxCount = 50;
const int kMaxConcurrent = 3;
const int kMaxImageEdge = 4096;

/**
 * @brief       取文件名的小写扩展名
 *
 * @param[in]   {fileName} const QString& 文件名
 * @return      字符串结果
 * @doxygen_sig_fp 945227b116fc6655
 */
QString ext_of(const QString &fileName)
{
    return QFileInfo(fileName).suffix().toLower();
}

/**
 * @brief       构造带鉴权头的 multipart 上传请求
 *
 * @param[in]   {url} const QString& 请求地址
 * @param[in]   {apiKey} const QString& API Key
 * @return      构造好的网络请求
 * @doxygen_sig_fp 343f79529f64deee
 */
QNetworkRequest make_multipart_request(const QString &url, const QString &apiKey)
{
    QNetworkRequest req{QUrl(url)};
    req.setRawHeader("x-api-key", apiKey.toUtf8());
    req.setRawHeader("anthropic-version", "2023-06-01");
    req.setRawHeader("accept", "application/json");
    req.setRawHeader("user-agent", QByteArray("ai_chat/") + APP_VERSION);
    req.setRawHeader("anthropic-beta", "files-api-2025-04-14");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    return req;
}

} // namespace

/**
 * @brief       构造附件管理器
 *
 * @param[in]   {settings} AppSettings* 设置对象
 * @param[in]   {parent} QObject* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 8f017ea635e25b2b
 */
AttachmentManager::AttachmentManager(AppSettings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
{
    m_nam = new QNetworkAccessManager(this);
}

/**
 * @brief       析构 AttachmentManager 对象
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 836d688af602e7ec
 */
AttachmentManager::~AttachmentManager()
{
    shutdown();
}

/**
 * @brief       设置内联附件模式：开启后草稿附件不再上传 DeepSeek，直接标记为就绪等待随请求内联发送
 *
 * @param[in]   {inline_mode} bool 是否开启内联附件模式（非 DeepSeek 协议）
 * @return      none
 * @doxygen_sig_fp 610b831e5f989dfb
 */
void AttachmentManager::set_inline_mode(bool inline_mode)
{
    m_inline_mode = inline_mode;
}

/**
 * @brief       返回允许上传的扩展名列表
 *
 * @return      字符串列表
 * @doxygen_sig_fp 7c7780799736f14c
 */
QStringList AttachmentManager::accepted_extensions()
{
    static const QStringList exts = {
        // 图片（不含 heic/heif）
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("gif"), QStringLiteral("bmp"),
        // 文档
        QStringLiteral("pdf"), QStringLiteral("doc"), QStringLiteral("docx"),
        QStringLiteral("ppt"), QStringLiteral("pptx"), QStringLiteral("xls"),
        QStringLiteral("xlsx"), QStringLiteral("rtf"), QStringLiteral("txt"),
        QStringLiteral("md"), QStringLiteral("markdown"), QStringLiteral("csv"),
        QStringLiteral("tsv"), QStringLiteral("json"), QStringLiteral("jsonl"),
        QStringLiteral("xml"), QStringLiteral("html"), QStringLiteral("htm"),
        QStringLiteral("css"), QStringLiteral("scss"), QStringLiteral("less"),
        QStringLiteral("js"), QStringLiteral("jsx"), QStringLiteral("ts"),
        QStringLiteral("tsx"), QStringLiteral("mjs"), QStringLiteral("cjs"),
        QStringLiteral("py"), QStringLiteral("java"), QStringLiteral("c"),
        QStringLiteral("cc"), QStringLiteral("cpp"), QStringLiteral("cxx"),
        QStringLiteral("h"), QStringLiteral("hpp"), QStringLiteral("hh"),
        QStringLiteral("cs"), QStringLiteral("go"), QStringLiteral("rs"),
        QStringLiteral("php"), QStringLiteral("rb"), QStringLiteral("swift"),
        QStringLiteral("kt"), QStringLiteral("kts"), QStringLiteral("scala"),
        QStringLiteral("lua"), QStringLiteral("r"), QStringLiteral("pl"),
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("bat"), QStringLiteral("cmd"), QStringLiteral("ps1"),
        QStringLiteral("yaml"), QStringLiteral("yml"), QStringLiteral("toml"),
        QStringLiteral("ini"), QStringLiteral("cfg"), QStringLiteral("conf"),
        QStringLiteral("env"), QStringLiteral("log"), QStringLiteral("sql"),
        QStringLiteral("graphql"), QStringLiteral("gql"), QStringLiteral("proto"),
        QStringLiteral("dockerfile"), QStringLiteral("tex"), QStringLiteral("epub"),
        QStringLiteral("mobi"), QStringLiteral("azw3"), QStringLiteral("rst"),
        QStringLiteral("org"), QStringLiteral("adoc"), QStringLiteral("vue"),
        QStringLiteral("svelte"), QStringLiteral("dart"), QStringLiteral("sqlite"),
        QStringLiteral("makefile"), QStringLiteral("cmake"), QStringLiteral("gradle")
    };
    return exts;
}

/**
 * @brief       判断扩展名是否在上传白名单内
 *
 * @param[in]   {fileName} const QString& 文件名
 * @return      判断结果
 * @doxygen_sig_fp 6073dcdb3e525df1
 */
bool AttachmentManager::is_extension_allowed(const QString &fileName)
{
    const QString ext = ext_of(fileName);
    if (ext.isEmpty())
        return false;
    return accepted_extensions().contains(ext);
}

/**
 * @brief       判断扩展名是否为图片类型
 *
 * @param[in]   {fileName} const QString& 文件名
 * @return      判断结果
 * @doxygen_sig_fp 2157337e1b046424
 */
bool AttachmentManager::is_image_extension(const QString &fileName)
{
    static const QStringList img = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("gif"), QStringLiteral("bmp")
    };
    return img.contains(ext_of(fileName));
}

/**
 * @brief       根据扩展名确定上传 purpose
 *
 * @param[in]   {fileName} const QString& 文件名
 * @return      整数结果
 * @doxygen_sig_fp 75853c8fd40bdeb4
 */
int AttachmentManager::purpose_for(const QString &fileName)
{
    const QString ext = ext_of(fileName);
    if (is_image_extension(fileName))
        return PurposeNone;
    if (ext == QLatin1String("pdf") || ext == QLatin1String("doc")
        || ext == QLatin1String("docx") || ext == QLatin1String("ppt")
        || ext == QLatin1String("pptx"))
        return PurposeRichLayout;
    return PurposeUserData;
}

/**
 * @brief       返回该文件允许的最大字节数
 *
 * @param[in]   {fileName} const QString& 文件名
 * @return      整数结果
 * @doxygen_sig_fp 8d2c88c0f4472cfe
 */
qint64 AttachmentManager::max_file_size(const QString &fileName)
{
    const int p = purpose_for(fileName);
    if (p == PurposeNone || p == PurposeRichLayout)
        return kLargeLimit;
    return kSmallLimit;
}

/**
 * @brief       返回单条消息附件数量上限
 *
 * @return      整数结果
 * @doxygen_sig_fp 24ef77cebb12dc25
 */
int AttachmentManager::max_attachment_count()
{
    return kMaxCount;
}

/**
 * @brief       根据扩展名推断 MIME 类型
 *
 * @param[in]   {fileName} const QString& 文件名
 * @return      字符串结果
 * @doxygen_sig_fp 08a7e356f8204353
 */
QString AttachmentManager::mime_for(const QString &fileName)
{
    const QMimeDatabase db;
    const QMimeType mt = db.mimeTypeForFile(fileName, QMimeDatabase::MatchExtension);
    if (mt.isValid())
        return mt.name();
    return QStringLiteral("application/octet-stream");
}

/**
 * @brief       长边超过限制时等比缩放图片
 *
 * @param[in]   {image} const QImage& 图片对象
 * @param[out]  {scaled} bool* 输出参数
 * @return      处理后的图片
 * @doxygen_sig_fp 8e8baff75d57df7c
 */
QImage AttachmentManager::scale_image_if_needed(const QImage &image, bool *scaled)
{
    if (scaled)
        *scaled = false;
    if (image.isNull())
        return image;
    const int max_edge = qMax(image.width(), image.height());
    if (max_edge <= kMaxImageEdge)
        return image;
    if (scaled)
        *scaled = true;
    // 使用 double 比例计算并保证目标宽/高至少为 1，避免极细长图整数除法把短边算成 0
    const double ratio = double(kMaxImageEdge) / max_edge;
    const int w = qMax(1, qRound(image.width() * ratio));
    const int h = qMax(1, qRound(image.height() * ratio));
    return image.scaled(w, h, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

/**
 * @brief       校验附件的格式、大小和数量
 *
 * @param[in]   {fileName} const QString& 文件名
 * @param[in]   {size} qint64 文件大小（字节）
 * @param[in]   {existingCount} int 当前已有附件数量
 * @return      字符串结果
 * @doxygen_sig_fp a4d5a7d26090a1bf
 */
QString AttachmentManager::validate_attachment(const QString &fileName, qint64 size, int existingCount)
{
    if (existingCount >= kMaxCount)
        return QStringLiteral("单条消息最多添加 %1 个附件").arg(kMaxCount);
    if (!is_extension_allowed(fileName))
        return QStringLiteral("不支持的文件格式：%1").arg(QFileInfo(fileName).suffix());
    if (size <= 0)
        return QStringLiteral("文件为空：%1").arg(QFileInfo(fileName).fileName());
    const qint64 limit = max_file_size(fileName);
    if (size > limit)
        return QStringLiteral("文件大小超过限制（%1 MB）：%2")
            .arg(limit / kMb)
            .arg(QFileInfo(fileName).fileName());
    return QString();
}

/**
 * @brief       获取并创建附件存储目录
 *
 * @return      字符串结果
 * @doxygen_sig_fp d04e624f6a6943a9
 */
QString AttachmentManager::attachments_dir() const
{
    QString base = m_settings ? m_settings->data_dir()
                              : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString dir = QDir(base).filePath(QStringLiteral("attachments"));
    QDir().mkpath(dir);
    return dir;
}

/**
 * @brief       将文件名转换为安全的本地文件名
 *
 * @param[in]   {name} const QString& 名称
 * @return      字符串结果
 * @doxygen_sig_fp 22243876ae7eebd3
 */
QString AttachmentManager::safe_file_name(const QString &name)
{
    QString n = QFileInfo(name).fileName().trimmed();
    if (n.isEmpty())
        n = QStringLiteral("file");
    n.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1f]")), QStringLiteral("_"));
    while (n.endsWith(QLatin1Char('.')) || n.endsWith(QLatin1Char(' ')))
        n.chop(1);
    if (n.isEmpty())
        n = QStringLiteral("file");
    return n;
}

/**
 * @brief       将图片保存到本地附件目录
 *
 * @param[in]   {id} const QString& 对象标识
 * @param[in]   {originalName} const QString& 原始文件名
 * @param[in]   {image} const QImage& 图片对象
 * @return      字符串结果
 * @doxygen_sig_fp 86e8a7f271722b32
 */
QString AttachmentManager::persist_image(const QString &id, const QString &originalName, const QImage &image)
{
    const QString dir = QDir(attachments_dir()).filePath(id);
    QDir().mkpath(dir);
    const QString ext = ext_of(originalName);
    bool scaled = false;
    const QImage out = scale_image_if_needed(image, &scaled);

    const QString stem = QFileInfo(safe_file_name(originalName)).completeBaseName();
    if (!scaled && (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")
                    || ext == QLatin1String("png") || ext == QLatin1String("webp"))) {
        // 未缩放时保留原编码与原文件，由调用方复制；此处写出缩放后的图
    }

    QString fmt;
    QString suffix;
    if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")) {
        fmt = QStringLiteral("jpg");
        suffix = QStringLiteral(".jpg");
    } else if (ext == QLatin1String("webp")) {
        fmt = QStringLiteral("webp");
        suffix = QStringLiteral(".webp");
    } else {
        fmt = QStringLiteral("png");
        suffix = QStringLiteral(".png");
    }
    const QString path = QDir(dir).filePath(stem + suffix);
    out.save(path, fmt.toLatin1().constData(), 92);
    return path;
}

/**
 * @brief       按路径校验并添加多个附件
 *
 * @param[in]   {paths} const QStringList& 文件路径列表
 * @param[in]   {existingCount} int 当前已有附件数量
 * @param[out]  {errors} QStringList* 错误信息输出列表
 * @return      附件列表
 * @doxygen_sig_fp 376e314f790a374a
 */
QVector<llm::MessageAttachment> AttachmentManager::add_files(const QStringList &paths, int existingCount,
                                                             QStringList *errors)
{
    QVector<llm::MessageAttachment> created;
    for (const QString &path : paths) {
        const QFileInfo fi(path);
        // 检查是否已有缩略处理前先做扩展名校验
        const QString baseError = validate_attachment(fi.fileName(), fi.size(),
                                                      existingCount + created.size());
        if (!baseError.isEmpty()) {
            if (errors)
                *errors << baseError;
            continue;
        }

        llm::MessageAttachment att;
        att.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        att.name = fi.fileName();
        att.size = fi.size();
        att.mime = mime_for(att.name);
        att.isImage = is_image_extension(att.name);
        // 内联模式下图片随请求 base64 发送，本地就绪即可，无需走 DeepSeek 文件上传
        att.uploadState = m_inline_mode ? QStringLiteral("ready") : QStringLiteral("pending");

        const QString dir = QDir(attachments_dir()).filePath(att.id);
        QDir().mkpath(dir);

        if (att.isImage) {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const QImage image = reader.read();
            if (image.isNull()) {
                QDir(dir).removeRecursively();
                if (errors)
                    *errors << QStringLiteral("无法读取图片：%1").arg(att.name);
                continue;
            }
            const QString ext = ext_of(att.name);
            bool scaled = false;
            scale_image_if_needed(image, &scaled);
            if (!scaled && (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg")
                            || ext == QLatin1String("png") || ext == QLatin1String("webp"))) {
                att.localPath = QDir(dir).filePath(safe_file_name(att.name));
                if (!QFile::copy(path, att.localPath)) {
                    QDir(dir).removeRecursively();
                    if (errors)
                        *errors << QStringLiteral("无法保存文件：%1").arg(att.name);
                    continue;
                }
            } else {
                att.localPath = persist_image(att.id, att.name, image);
                if (att.localPath.isEmpty() || !QFileInfo::exists(att.localPath)) {
                    QDir(dir).removeRecursively();
                    if (errors)
                        *errors << QStringLiteral("图片处理失败：%1").arg(att.name);
                    continue;
                }
            }
            att.mime = mime_for(att.localPath);
        } else {
            att.localPath = QDir(dir).filePath(safe_file_name(att.name));
            if (!QFile::copy(path, att.localPath)) {
                QDir(dir).removeRecursively();
                if (errors)
                    *errors << QStringLiteral("无法保存文件：%1").arg(att.name);
                continue;
            }
        }

        Job job;
        job.att = att;
        job.draft = true;
        m_jobs.insert(att.id, job);
        created.append(att);
        emit attachment_added(att);
        if (!m_inline_mode)
            enqueue(att.id);
    }
    return created;
}

/**
 * @brief       从粘贴图片创建附件对象
 *
 * @param[in]   {image} const QImage& 图片对象
 * @param[in]   {existingCount} int 当前已有附件数量
 * @param[out]  {ok} bool* 是否成功输出
 * @param[out]  {error} QString* 错误信息输出
 * @return      附件对象
 * @doxygen_sig_fp a773ca406583aeea
 */
llm::MessageAttachment AttachmentManager::add_image(const QImage &image, int existingCount, bool *ok,
                                                    QString *error)
{
    if (ok)
        *ok = false;
    if (image.isNull()) {
        if (error)
            *error = QStringLiteral("剪贴板中没有可用图片");
        return llm::MessageAttachment();
    }
    if (existingCount >= kMaxCount) {
        if (error)
            *error = QStringLiteral("单条消息最多添加 %1 个附件").arg(kMaxCount);
        return llm::MessageAttachment();
    }
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString dir = QDir(attachments_dir()).filePath(id);
    QDir().mkpath(dir);
    const QString name = QStringLiteral("粘贴图片.png");
    const QString path = persist_image(id, name, image);
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        QDir(dir).removeRecursively();
        if (error)
            *error = QStringLiteral("图片保存失败");
        return llm::MessageAttachment();
    }
    const qint64 size = QFileInfo(path).size();
    if (size > kLargeLimit) {
        QDir(dir).removeRecursively();
        if (error)
            *error = QStringLiteral("图片大小超过限制（%1 MB）").arg(kLargeLimit / kMb);
        return llm::MessageAttachment();
    }

    llm::MessageAttachment att;
    att.id = id;
    att.name = name;
    att.size = size;
    att.mime = QStringLiteral("image/png");
    att.isImage = true;
    att.localPath = path;
    att.uploadState = m_inline_mode ? QStringLiteral("ready") : QStringLiteral("pending");

    Job job;
    job.att = att;
    job.draft = true;
    m_jobs.insert(id, job);
    emit attachment_added(att);
    if (!m_inline_mode)
        enqueue(id);
    if (ok)
        *ok = true;
    return att;
}

/**
 * @brief       按 ID 获取附件元信息
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      附件对象
 * @doxygen_sig_fp 468ab84635f320c9
 */
llm::MessageAttachment AttachmentManager::attachment(const QString &id) const
{
    const auto it = m_jobs.constFind(id);
    if (it == m_jobs.constEnd())
        return llm::MessageAttachment();
    return it->att;
}

/**
 * @brief       判断附件 ID 是否存在
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      判断结果
 * @doxygen_sig_fp 26d3d68a057ea8f6
 */
bool AttachmentManager::has_attachment(const QString &id) const
{
    return m_jobs.contains(id);
}

/**
 * @brief       将附件加入上传队列并回调结果
 *
 * @param[in]   {att} const llm::MessageAttachment& 附件对象
 * @param[in]   {callback} std::function<void(bool, const llm::MessageAttachment&, const QString&)> 上传完成回调
 * @return      none
 * @doxygen_sig_fp b01ca6ce2a67f6fe
 */
void AttachmentManager::upload_attachment(
    const llm::MessageAttachment &att,
    std::function<void(bool, const llm::MessageAttachment &, const QString &)> callback)
{
    if (att.id.isEmpty() || att.localPath.isEmpty() || !QFileInfo::exists(att.localPath)) {
        if (callback)
            callback(false, att, QStringLiteral("附件本地文件不存在"));
        return;
    }
    // 同一附件已有未完成的回调时，先以失败通知旧等待方，避免其永久挂起
    {
        auto pending = m_jobs.find(att.id);
        if (pending != m_jobs.end() && pending->callback) {
            auto old_cb = std::move(pending->callback);
            pending->callback = nullptr;
            const llm::MessageAttachment old_att = pending->att;
            old_cb(false, old_att, QStringLiteral("上传已被新的请求替换"));
        }
    }
    auto it = m_jobs.find(att.id);
    if (it == m_jobs.end()) {
        Job job;
        job.att = att;
        job.draft = false;
        job.callback = std::move(callback);
        job.att.uploadState = QStringLiteral("pending");
        job.att.uploadError.clear();
        m_jobs.insert(att.id, job);
    } else {
        it->att = att;
        it->att.uploadState = QStringLiteral("pending");
        it->att.uploadError.clear();
        it->att.serverId.clear();
        it->callback = std::move(callback);
        it->cancelled = false;
        // 已有任务正在上传时，先标记取消并等待完成后再重新入队
        if (it->reply) {
            it->cancelled = true;
            it->reply->abort();
        }
        if (it->draft)
            emit attachment_updated(it->att);
    }
    enqueue(att.id);
}

/**
 * @brief       重新上传指定附件
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp bc7579ae7b09bfee
 */
void AttachmentManager::retry_upload(const QString &id)
{
    // 内联模式下图片不需要上传，忽略重试请求
    if (m_inline_mode)
        return;
    auto it = m_jobs.find(id);
    if (it == m_jobs.end())
        return;
    it->cancelled = false;
    it->att.uploadState = QStringLiteral("pending");
    it->att.uploadError.clear();
    it->att.serverId.clear();
    emit attachment_updated(it->att);
    enqueue(id);
}

/**
 * @brief       移除附件并取消上传任务
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp bee505478ef714b9
 */
void AttachmentManager::remove_attachment(const QString &id)
{
    auto it = m_jobs.find(id);
    if (it != m_jobs.end()) {
        it->cancelled = true;
        if (it->reply)
            it->reply->abort();
        const QString serverId = it->att.serverId;
        m_jobs.erase(it);
        if (!serverId.isEmpty() && !m_shutdown)
            send_delete(serverId);
    }
    QDir(attachments_dir() + QLatin1Char('/') + id).removeRecursively();
    emit attachment_removed(id);
}

/**
 * @brief       关闭管理器并中止所有上传
 *
 * @return      none
 * @doxygen_sig_fp 59e03c6fb024f722
 */
void AttachmentManager::shutdown()
{
    m_shutdown = true;
    for (auto &job : m_jobs) {
        job.cancelled = true;
        if (job.reply)
            job.reply->abort();
    }
    m_queue.clear();
}

/**
 * @brief       取消指定附件的上传，并以失败回调通知等待方
 *
 * 若上传正在进行则先中止 reply；中止后重新查找任务，避免迭代器失效。
 * 取消后状态为 failed，on_upload_reply 不会把它重新入队。
 * 非草稿任务直接移除，草稿保留以便界面继续显示。
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp 24d63675eddf68e6
 */
void AttachmentManager::cancel_upload(const QString &id)
{
    auto it = m_jobs.find(id);
    if (it == m_jobs.end())
        return;
    const QString error = QStringLiteral("已停止上传");
    it->cancelled = true;
    it->att.uploadState = QStringLiteral("failed");
    it->att.uploadError = error;
    if (it->reply)
        it->reply->abort();   // 可能同步触发 on_upload_reply，之后需要重新查找

    it = m_jobs.find(id);
    if (it == m_jobs.end())
        return;
    auto cb = std::move(it->callback);
    it->callback = nullptr;
    const llm::MessageAttachment att = it->att;
    if (!it->draft)
        m_jobs.erase(it);
    emit attachment_updated(att);
    if (cb)
        cb(false, att, error);
}

/**
 * @brief       尽力请求服务端删除不再使用的文件（不依赖草稿任务存在）
 * @param[in]   {serverId} const QString& 服务端文件 ID
 * @return      none
 * @doxygen_sig_fp 242bbae4676b47c8
 */
void AttachmentManager::remove_server_file(const QString &serverId)
{
    const QString id = serverId.trimmed();
    if (id.isEmpty() || m_shutdown)
        return;
    send_delete(id);
}

/**
 * @brief       将附件加入上传队列
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp 246eaad5b5524f7d
 */
void AttachmentManager::enqueue(const QString &id)
{
    if (m_shutdown)
        return;
    if (!m_queue.contains(id))
        m_queue.enqueue(id);
    start_next();
}

/**
 * @brief       启动队列中下一个上传任务
 *
 * @return      none
 * @doxygen_sig_fp 19c70753ae0bb981
 */
void AttachmentManager::start_next()
{
    while (m_active < kMaxConcurrent && !m_queue.isEmpty()) {
        const QString id = m_queue.dequeue();
        auto it = m_jobs.find(id);
        if (it == m_jobs.end() || it->cancelled)
            continue;
        if (it->att.uploadState != QLatin1String("pending"))
            continue;
        start_upload(id);
    }
}

/**
 * @brief       发起单个附件的上传请求
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp deb647d91d36a07a
 */
void AttachmentManager::start_upload(const QString &id)
{
    auto it = m_jobs.find(id);
    if (it == m_jobs.end())
        return;
    it->att.uploadState = QStringLiteral("uploading");
    it->att.uploadError.clear();
    if (it->draft) {
        const llm::MessageAttachment att_copy = it->att;
        emit attachment_updated(att_copy);
        // 槽函数可能移除附件或改动哈希表，重新查找后再取引用
        it = m_jobs.find(id);
        if (it == m_jobs.end() || it->cancelled)
            return;
    }
    Job &job = it.value();

    QFile *file = new QFile(job.att.localPath);
    if (!file->open(QIODevice::ReadOnly)) {
        delete file;
        const QString error = QStringLiteral("无法读取附件文件");
        job.att.uploadState = QStringLiteral("failed");
        job.att.uploadError = error;
        const llm::MessageAttachment att = job.att;
        const bool draft = job.draft;
        auto cb = job.callback;
        job.callback = nullptr;
        if (!draft)
            m_jobs.erase(it);
        emit attachment_updated(att);
        if (cb)
            cb(false, att, error);
        start_next();
        return;
    }

    const QString base = DeepSeekAdapter::normalize_base_url(m_settings ? m_settings->base_url() : QString());
    const QString url = base + QStringLiteral("/anthropic/v1/files");
    const QString apiKey = m_settings ? m_settings->api_key() : QString();

    QHttpMultiPart *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    const int purpose = purpose_for(job.att.name);
    if (purpose != PurposeNone) {
        QHttpPart purposePart;
        purposePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                              QVariant(QStringLiteral("form-data; name=\"purpose\"")));
        purposePart.setBody(purpose == PurposeRichLayout ? "rich_layout_recognition" : "user_data");
        multi->append(purposePart);
    }

    QHttpPart filePart;
    const QString upload_name = QFileInfo(job.att.localPath).fileName();
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QVariant(QStringLiteral("form-data; name=\"file\"; filename=\"%1\"").arg(upload_name)));
    const QString mime = job.att.mime.isEmpty() ? mime_for(upload_name) : job.att.mime;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(mime));
    filePart.setBodyDevice(file);
    file->setParent(multi);
    multi->append(filePart);

    const QNetworkRequest req = make_multipart_request(url, apiKey);
    QNetworkReply *reply = m_nam->post(req, multi);
    multi->setParent(reply);
    job.reply = reply;
    ++m_active;
    connect(reply, &QNetworkReply::finished, this, [this, id, reply]() { on_upload_reply(id, reply); });
}

/**
 * @brief       处理文件上传响应并更新附件状态
 *
 * @param[in]   {id} const QString& 对象标识
 * @param[in]   {reply} QNetworkReply* 网络回复对象
 * @return      none
 * @doxygen_sig_fp 107962c3dff6b8cf
 */
void AttachmentManager::on_upload_reply(const QString &id, QNetworkReply *reply)
{
    reply->deleteLater();
    if (m_active > 0)
        --m_active;

    auto it = m_jobs.find(id);
    if (it == m_jobs.end()) {
        start_next();
        return;
    }
    Job &job = it.value();
    job.reply = nullptr;

    if (job.cancelled) {
        // 已被重新排队或移除：若仍在队列中则恢复 pending
        job.cancelled = false;
        if (job.att.uploadState == QLatin1String("uploading"))
            job.att.uploadState = QStringLiteral("pending");
        start_next();
        if (!m_queue.contains(id) && job.att.uploadState == QLatin1String("pending") && !m_shutdown)
            enqueue(id);
        return;
    }

    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError nerr = reply->error();
    const QByteArray body = reply->readAll();
    QString serverId;
    if (nerr == QNetworkReply::NoError && status >= 200 && status < 300) {
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            serverId = obj.value(QStringLiteral("id")).toString();
            if (serverId.isEmpty())
                serverId = obj.value(QStringLiteral("data")).toObject().value(QStringLiteral("id")).toString();
            if (serverId.isEmpty())
                serverId = obj.value(QStringLiteral("file")).toObject().value(QStringLiteral("id")).toString();
        }
    }

    if (!serverId.isEmpty()) {
        job.att.serverId = serverId;
        job.att.uploadState = QStringLiteral("uploaded");
        job.att.uploadError.clear();
        const llm::MessageAttachment att = job.att;
        auto cb = job.callback;
        job.callback = nullptr;
        const bool draft = job.draft;
        if (!draft)
            m_jobs.erase(it);
        emit attachment_updated(att);
        if (cb)
            cb(true, att, QString());
    } else {
        QString errText;
        if (status >= 400) {
            const QString reqId = QString::fromUtf8(reply->rawHeader("request-id"));
            llm::LlmError e = llm::classify_http_error(status, body, reqId);
            errText = llm::error_user_message(e);
        } else if (nerr != QNetworkReply::NoError) {
            errText = QStringLiteral("上传失败：") + reply->errorString();
        } else {
            errText = QStringLiteral("上传失败：服务端未返回文件 ID");
        }
        job.att.uploadState = QStringLiteral("failed");
        job.att.uploadError = errText;
        const llm::MessageAttachment att = job.att;
        auto cb = job.callback;
        job.callback = nullptr;
        const bool draft = job.draft;
        if (!draft)
            m_jobs.erase(it);
        emit attachment_updated(att);
        if (cb)
            cb(false, att, errText);
    }
    start_next();
}

/**
 * @brief       请求服务端删除不再使用的文件
 *
 * @param[in]   {serverId} const QString& 服务端文件 ID
 * @return      none
 * @doxygen_sig_fp 20361ae79093ae4c
 */
void AttachmentManager::send_delete(const QString &serverId)
{
    if (!m_settings || serverId.isEmpty())
        return;
    const QString base = DeepSeekAdapter::normalize_base_url(m_settings->base_url());
    const QString url = base + QStringLiteral("/anthropic/v1/files/")
        + QString::fromLatin1(QUrl::toPercentEncoding(serverId));
    const QNetworkRequest req = DeepSeekAdapter::make_api_request(url, m_settings->api_key(), true, false);
    QNetworkReply *reply = m_nam->deleteResource(req);
    connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
}