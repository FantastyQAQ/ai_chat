/**
 * @file        deepseek_adapter.cpp
 * @brief       DeepSeek / Anthropic / OpenAI 适配器实现：请求体组装、图片内联、SSE 处理、空闲超时与重试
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

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSize>
#include <QUrl>

#include <cmath>

namespace {

const int kIdleTimeoutMs = 300 * 1000;
// 参考 deepseek-harness pi-ai 默认请求图片策略：单边 ≤2000px、总像素 ≤2048×2048、单张原始字节 ≤0.75MiB
const int kInlineImageMaxDimension = 2000;
const qint64 kInlineImageMaxPixels = 2048LL * 2048LL;
const qint64 kInlineImageMaxBytes = 768LL * 1024LL;
const int kInlineImageMaxRounds = 10;
const int kJpegQualities[] = {85, 75, 60};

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
 * @brief       返回指定日期的中文星期文本（如“星期一”）
 *
 * @param[in]   {date} const QDate& 日期
 * @return      星期文本
 * @doxygen_sig_fp 6e7e22e9132849af
 */
QString weekday_text(const QDate &date)
{
    static const char *weekdays[] = {"", "一", "二", "三", "四", "五", "六", "日"};
    const int dow = date.dayOfWeek();
    return QStringLiteral("星期") + QString::fromUtf8(weekdays[qBound(1, dow, 7)]);
}

/**
 * @brief       把助手消息的文本块拼接为纯文本（被思考或工具隔开的文本之间补空行）
 *
 * @param[in]   {m} const llm::Message& 助手消息
 * @return      拼接后的纯文本
 * @doxygen_sig_fp 353c35e0b87c6ca0
 */
QString assistant_plain_text(const llm::Message &m)
{
    QString text;
    bool need_separator = false;
    for (const llm::MessageBlock &b : m.blocks) {
        if (b.type == QLatin1String("text")) {
            if (!text.isEmpty() && need_separator)
                text += QStringLiteral("\n\n");
            text += b.text;
            need_separator = false;
        } else if (!text.isEmpty()) {
            need_separator = true;
        }
    }
    return text.trimmed();
}

/**
 * @brief       规范化 latest_reminder 快照为服务端要求的五段格式
 *
 * 兼容旧版本落盘的四段快照（如“2026年12月26日,星期六,Web,简体中文”）与中文日期；
 * 无法识别的内容返回空字符串，由调用方决定跳过或回退。
 *
 * @param[in]   {snapshot} const QString& 本地保存的快照文本
 * @return      合法的五段文本；无法识别时为空
 * @doxygen_sig_fp 79b100f26f9f8e57
 */
QString normalize_reminder_snapshot(const QString &snapshot)
{
    const QString trimmed = snapshot.trimmed();
    if (trimmed.isEmpty())
        return QString();
    const QStringList parts = trimmed.split(QLatin1Char(','), Qt::KeepEmptyParts);
    if (parts.size() < 4)
        return QString();

    static const QRegularExpression iso_re(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));
    static const QRegularExpression cn_re(QStringLiteral("^(\\d{4})年(\\d{1,2})月(\\d{1,2})日$"));
    QString date = parts.at(0).trimmed();
    if (!iso_re.match(date).hasMatch()) {
        const QRegularExpressionMatch m = cn_re.match(date);
        if (!m.hasMatch())
            return QString();
        date = QStringLiteral("%1-%2-%3")
                   .arg(m.captured(1))
                   .arg(m.captured(2).toInt(), 2, 10, QLatin1Char('0'))
                   .arg(m.captured(3).toInt(), 2, 10, QLatin1Char('0'));
    }

    QString weekday = parts.at(1).trimmed();
    if (weekday.isEmpty()) {
        const QDate d = QDate::fromString(date, QStringLiteral("yyyy-MM-dd"));
        if (!d.isValid())
            return QString();
        weekday = weekday_text(d);
    }

    // 旧四段为“日期,星期,平台,语言”，缺地区段时补空地区；五段及以上保留原地区段
    QString region;
    QString platform;
    QString language;
    if (parts.size() == 4) {
        platform = parts.at(2).trimmed();
        language = parts.at(3).trimmed();
    } else {
        region = parts.at(2).trimmed();
        platform = parts.at(3).trimmed();
        language = parts.at(4).trimmed();
    }
    if (platform.isEmpty())
        platform = QStringLiteral("Web");
    // 服务端只接受受支持的原生语言名，旧快照的“简体中文”统一归一为“中文”
    QString lang = QStringLiteral("中文");
    if (language.compare(QLatin1String("English"), Qt::CaseInsensitive) == 0
        || language == QLatin1String("英文") || language.compare(QLatin1String("en"), Qt::CaseInsensitive) == 0)
        lang = QStringLiteral("English");

    return date + QLatin1Char(',') + weekday + QLatin1Char(',') + region + QLatin1Char(',') + platform
        + QLatin1Char(',') + lang;
}

/**
 * @brief       判断用户消息是否有可用于基础模型请求的内容（文本或非图片附件）
 *
 * @param[in]   {m} const llm::Message& 用户消息
 * @return      有可发送内容返回 true
 * @doxygen_sig_fp 9e3147588a21bbbe
 */
bool user_message_has_basic_content(const llm::Message &m)
{
    if (!m.text.isEmpty())
        return true;
    for (const auto &a : m.attachments) {
        if (attachment_usable(a) && !a.isImage)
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

/**
 * @brief       构造回放的 read_link 工具结果块
 *
 * 无原始 raw 块时按协议结构补齐：signature 与 kind 在顶层，正文放在
 * content.content.source.data（document 结构），标题与发布日期为空时用 JSON null。
 *
 * @param[in]   {tool_use} const llm::MessageBlock& 配对的 server_tool_use 块
 * @param[in]   {result_block} const llm::MessageBlock& 结果块
 * @return      web_fetch_tool_result JSON 对象
 * @doxygen_sig_fp ef8a79fef9f63e83
 */
QJsonObject build_read_link_result(const llm::MessageBlock &tool_use, const llm::MessageBlock &result_block)
{
    QJsonObject raw = result_block.raw;
    if (raw.isEmpty()) {
        QJsonObject source;
        source.insert(QStringLiteral("type"), QStringLiteral("text"));
        source.insert(QStringLiteral("media_type"), QStringLiteral("text/plain"));
        source.insert(QStringLiteral("data"), result_block.fetch.text);

        QJsonObject document;
        document.insert(QStringLiteral("type"), QStringLiteral("document"));
        document.insert(QStringLiteral("source"), source);
        document.insert(QStringLiteral("title"),
                        result_block.fetch.title.isEmpty() ? QJsonValue(QJsonValue::Null)
                                                           : QJsonValue(result_block.fetch.title));

        QJsonObject fetch_content;
        fetch_content.insert(QStringLiteral("type"), QStringLiteral("web_fetch_result"));
        fetch_content.insert(QStringLiteral("url"), result_block.fetch.url);
        fetch_content.insert(QStringLiteral("content"), document);
        fetch_content.insert(QStringLiteral("published_at"),
                             result_block.fetch.publishedAt.isEmpty()
                                 ? QJsonValue(QJsonValue::Null)
                                 : QJsonValue(result_block.fetch.publishedAt));

        raw.insert(QStringLiteral("type"), QStringLiteral("web_fetch_tool_result"));
        raw.insert(QStringLiteral("tool_use_id"),
                   result_block.toolUseId.isEmpty() ? tool_use.id : result_block.toolUseId);
        raw.insert(QStringLiteral("kind"),
                   result_block.kind.isEmpty() ? QStringLiteral("read_link") : result_block.kind);
        raw.insert(QStringLiteral("signature"), result_block.resultSignature);
        raw.insert(QStringLiteral("content"), fetch_content);
        return raw;
    }

    if (!raw.contains(QStringLiteral("type")))
        raw.insert(QStringLiteral("type"), QStringLiteral("web_fetch_tool_result"));
    if (!raw.contains(QStringLiteral("tool_use_id")))
        raw.insert(QStringLiteral("tool_use_id"),
                   result_block.toolUseId.isEmpty() ? tool_use.id : result_block.toolUseId);
    // 若解析出的签名不在 raw 顶层，则补充一个顶层 signature 以便回放
    if (!raw.contains(QStringLiteral("signature")) && !result_block.resultSignature.isEmpty())
        raw.insert(QStringLiteral("signature"), result_block.resultSignature);
    return raw;
}

/**
 * @brief       按扩展名推断内联图片 MIME 类型
 *
 * @param[in]   {path} const QString& 图片本地路径
 * @return      MIME 类型字符串
 * @doxygen_sig_fp 29d8890aa931b2c5
 */
QString image_mime_for_path(const QString &path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    if (ext == QLatin1String("jpg") || ext == QLatin1String("jpeg"))
        return QStringLiteral("image/jpeg");
    if (ext == QLatin1String("webp"))
        return QStringLiteral("image/webp");
    if (ext == QLatin1String("gif"))
        return QStringLiteral("image/gif");
    if (ext == QLatin1String("bmp"))
        return QStringLiteral("image/bmp");
    return QStringLiteral("image/png");
}

/**
 * @brief       按 pi-ai 默认策略计算内联图片目标尺寸
 *
 * @param[in]   {size} const QSize& 原图尺寸
 * @return      等比缩放后的目标尺寸
 * @doxygen_sig_fp e93b3bc79bfea7c6
 */
QSize fit_inline_image_size(const QSize &size)
{
    if (!size.isValid() || size.isEmpty())
        return size;
    double scale = 1.0;
    const int long_edge = qMax(size.width(), size.height());
    if (long_edge > kInlineImageMaxDimension)
        scale = qMin(scale, double(kInlineImageMaxDimension) / long_edge);
    const qint64 pixels = qint64(size.width()) * size.height();
    if (pixels > kInlineImageMaxPixels)
        scale = qMin(scale, std::sqrt(double(kInlineImageMaxPixels) / double(pixels)));
    if (scale >= 1.0)
        return size;
    return QSize(qMax(1, qRound(size.width() * scale)), qMax(1, qRound(size.height() * scale)));
}

/**
 * @brief       把超限图片重编码到单张字节上限内（透明图用 PNG，其余用 JPEG 质量阶梯）
 *
 * @param[in]   {source} const QImage& 已解码图片
 * @param[out]  {bytes} QByteArray* 编码后的图片字节
 * @param[out]  {mime} QString* 编码后的 MIME 类型
 * @return      成功返回 true
 * @doxygen_sig_fp d24f4a3c8e5505df
 */
bool encode_inline_image(const QImage &source, QByteArray *bytes, QString *mime)
{
    if (source.isNull() || !bytes || !mime)
        return false;
    const bool alpha = source.hasAlphaChannel();
    QImage current = source;
    const QSize fitted = fit_inline_image_size(source.size());
    if (fitted != source.size())
        current = source.scaled(fitted, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    for (int round = 0; round < kInlineImageMaxRounds; ++round) {
        QByteArray encoded;
        if (alpha) {
            QBuffer buffer(&encoded);
            if (!buffer.open(QIODevice::WriteOnly) || !current.save(&buffer, "PNG"))
                return false;
        } else {
            for (int quality : kJpegQualities) {
                encoded.clear();
                QBuffer buffer(&encoded);
                if (!buffer.open(QIODevice::WriteOnly) || !current.save(&buffer, "JPEG", quality))
                    return false;
                if (encoded.size() <= kInlineImageMaxBytes)
                    break;
            }
        }
        if (encoded.size() <= kInlineImageMaxBytes) {
            *bytes = encoded;
            *mime = alpha ? QStringLiteral("image/png") : QStringLiteral("image/jpeg");
            return true;
        }
        const int long_edge = qMax(current.width(), current.height());
        if (long_edge <= 1)
            return false;
        // 按体积比例收缩长边并至少减 1 像素，反复重编码直到落入字节上限
        const double divisor = qMax(1.2, std::sqrt(double(encoded.size()) / (0.85 * kInlineImageMaxBytes)));
        const int next_edge = qMax(1, qMin(long_edge - 1, int(long_edge / divisor)));
        const QSize next_size(qMax(1, qRound(double(current.width()) * next_edge / long_edge)),
                              qMax(1, qRound(double(current.height()) * next_edge / long_edge)));
        current = current.scaled(next_size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return false;
}

/**
 * @brief       读取图片附件并准备为可内联发送的字节与 MIME
 *
 * 已在限制内且格式为 PNG/JPEG/WebP 的图片直接透传原文件字节，避免无谓重编码；
 * 超出尺寸、像素或字节限制的图片按 pi-ai 默认策略缩放并重编码。
 *
 * @param[in]   {att} const llm::MessageAttachment& 图片附件
 * @param[out]  {bytes} QByteArray* 图片字节
 * @param[out]  {mime} QString* MIME 类型
 * @return      成功返回 true
 * @doxygen_sig_fp 95b9ca89c48f0027
 */
bool prepare_inline_image(const llm::MessageAttachment &att, QByteArray *bytes, QString *mime)
{
    if (!att.isImage || att.localPath.trimmed().isEmpty() || !bytes || !mime)
        return false;
    const QFileInfo info(att.localPath);
    if (!info.exists() || !info.isFile())
        return false;
    const QString ext = info.suffix().toLower();
    const bool passthrough_ext = ext == QLatin1String("png") || ext == QLatin1String("jpg")
                                 || ext == QLatin1String("jpeg") || ext == QLatin1String("webp");
    QImageReader reader(att.localPath);
    reader.setAutoTransform(true);
    const QSize source_size = reader.size();
    const bool within_limits = source_size.isValid()
                               && source_size.width() <= kInlineImageMaxDimension
                               && source_size.height() <= kInlineImageMaxDimension
                               && qint64(source_size.width()) * source_size.height() <= kInlineImageMaxPixels
                               && info.size() <= kInlineImageMaxBytes;
    if (passthrough_ext && within_limits) {
        QFile file(att.localPath);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        *bytes = file.readAll();
        *mime = image_mime_for_path(att.localPath);
        return !bytes->isEmpty();
    }
    const QImage image = reader.read();
    if (image.isNull())
        return false;
    return encode_inline_image(image, bytes, mime);
}

/**
 * @brief       构造协议对应的图片内容块（OpenAI image_url data URI 或 Anthropic base64 图片块）
 *
 * @param[in]   {anthropic} bool 是否为 anthropic-messages 协议
 * @param[in]   {bytes} const QByteArray& 图片字节
 * @param[in]   {mime} const QString& 图片 MIME 类型
 * @return      图片内容块 JSON 对象
 * @doxygen_sig_fp 3281c3ed13f68121
 */
QJsonObject build_inline_image_block(bool anthropic, const QByteArray &bytes, const QString &mime)
{
    const QString data = QString::fromLatin1(bytes.toBase64());
    QJsonObject block;
    if (anthropic) {
        block.insert(QStringLiteral("type"), QStringLiteral("image"));
        QJsonObject source;
        source.insert(QStringLiteral("type"), QStringLiteral("base64"));
        source.insert(QStringLiteral("media_type"), mime);
        source.insert(QStringLiteral("data"), data);
        block.insert(QStringLiteral("source"), source);
    } else {
        block.insert(QStringLiteral("type"), QStringLiteral("image_url"));
        QJsonObject image_url;
        image_url.insert(QStringLiteral("url"), QStringLiteral("data:%1;base64,%2").arg(mime, data));
        block.insert(QStringLiteral("image_url"), image_url);
    }
    return block;
}

/**
 * @brief       判断用户消息是否有可用于普通协议请求的内容（文本或可内联图片）
 *
 * @param[in]   {m} const llm::Message& 用户消息
 * @return      有可发送内容返回 true
 * @doxygen_sig_fp f6e8e5d8072e6e91
 */
bool user_message_has_plain_content(const llm::Message &m)
{
    if (!m.text.isEmpty())
        return true;
    for (const auto &a : m.attachments) {
        if (a.isImage && !a.localPath.trimmed().isEmpty() && QFileInfo::exists(a.localPath))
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
    // 服务端强制要求 5 个逗号分隔字段：YYYY-MM-DD,星期,地区(可空),平台,语言（与 chat-demo 空地区格式一致）
    return date.toString(QStringLiteral("yyyy-MM-dd")) + QLatin1Char(',') + weekday_text(date)
        + QStringLiteral(",,Web,中文");
}

/**
 * @brief       判断 DeepSeek 模型是否支持服务端工具、自动标题与 latest_reminder 扩展
 *
 * 官方接口实测（2026-12-28）：deepseek-v4-pro 遇到 tools（含 deepseek_read_url）、title 或
 * latest_reminder 角色均直接返回 400，并明确提示请改用 deepseek-flash；thinking 与 safety_check 仍可用。
 *
 * @param[in]   {model} const QString& 模型 ID（空串按默认模型 deepseek-flash 处理）
 * @return      支持扩展返回 true，否则返回 false
 * @doxygen_sig_fp b0136dbc8645a3f6
 */
bool DeepSeekAdapter::supports_deepseek_extensions(const QString &model)
{
    const QString resolved = model.trimmed().isEmpty() ? QString::fromLatin1(APP_DEFAULT_MODEL) : model.trimmed();
    return resolved == QLatin1String("deepseek-flash");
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

            content.append(build_read_link_result(b, result_block));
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
    const QString fallback = latest_reminder_text(date);
    QString last_reminder;
    auto append_reminder = [&](const QString &reminder) {
        if (reminder.isEmpty() || reminder == last_reminder)
            return;
        QJsonObject r;
        r.insert(QStringLiteral("role"), QStringLiteral("latest_reminder"));
        r.insert(QStringLiteral("content"), reminder);
        out.append(r);
        last_reminder = reminder;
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

        // 与 chat-demo 一致：历史轮按该轮回复保存的快照插入（旧四段快照归一为五段并保留原日期），
        // 缺少快照的历史轮（如 ZIP 导入）不插入，避免用今天的日期覆盖历史轮语义
        const QString r = normalize_reminder_snapshot(answer.latestReminder);
        append_reminder(r);
        out.append(build_user_message(m, r));
        QJsonObject assistant;
        assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        assistant.insert(QStringLiteral("content"), build_assistant_content(answer));
        out.append(assistant);
        ++i;
    }

    // 当前提问始终带本轮 reminder：无快照或快照无法识别时使用传入日期兜底
    QString cur_r = normalize_reminder_snapshot(current.latestReminder);
    if (cur_r.isEmpty())
        cur_r = fallback;
    append_reminder(cur_r);
    out.append(build_user_message(current, cur_r));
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
            const QJsonObject block = bv.toObject();
            const QString t = block.value(QStringLiteral("type")).toString();
            if (t != QLatin1String("image") && t != QLatin1String("document"))
                continue;
            // 仅 DeepSeek 文件上传块（source.type=file）需要 files beta 头；
            // anthropic-messages 的 base64 内联图片块不应触发该头
            const QString source_type = block.value(QStringLiteral("source")).toObject()
                                            .value(QStringLiteral("type")).toString();
            if (source_type == QLatin1String("file"))
                return true;
        }
    }
    return false;
}

/**
 * @brief       构建不含 DeepSeek 扩展的消息数组，用于 anthropic-messages 与 openai-completions 协议
 *
 * 参考 deepseek-harness pi-ai：图片附件以 base64 内联内容块随用户消息发送（非图片附件不发送）；
 * 无图片的用户消息与助手回复仍使用纯文本字符串，保持与既有接口的兼容。
 *
 * @param[in]   {history} const QVector<llm::Message>& 历史消息
 * @param[in]   {current} const llm::Message& 本轮用户消息
 * @param[in]   {protocol_name} const QString& 接入协议，anthropic-messages 生成 Anthropic 图片块，其余生成 OpenAI image_url
 * @return      消息数组
 * @doxygen_sig_fp bf2eaca60160143f
 */
QJsonArray DeepSeekAdapter::build_plain_messages(const QVector<llm::Message> &history, const llm::Message &current,
                                                 const QString &protocol_name)
{
    const bool anthropic = protocol_name == QLatin1String(protocol::kAnthropicMessages);
    // 用户消息：有可内联图片时组装内容块数组（图片块在前、文本块在后，对齐 DeepSeek 文件块顺序）；
    // 无图片时回退为纯文本字符串
    auto build_user = [&anthropic](const llm::Message &m) {
        QJsonObject obj;
        obj.insert(QStringLiteral("role"), QStringLiteral("user"));
        QJsonArray blocks;
        for (const auto &a : m.attachments) {
            QByteArray bytes;
            QString mime;
            if (!prepare_inline_image(a, &bytes, &mime))
                continue;
            blocks.append(build_inline_image_block(anthropic, bytes, mime));
        }
        if (blocks.isEmpty()) {
            obj.insert(QStringLiteral("content"), m.text);
            return obj;
        }
        if (!m.text.isEmpty()) {
            QJsonObject tb;
            tb.insert(QStringLiteral("type"), QStringLiteral("text"));
            tb.insert(QStringLiteral("text"), m.text);
            blocks.append(tb);
        }
        obj.insert(QStringLiteral("content"), blocks);
        return obj;
    };
    auto append_message = [&build_user](QJsonArray *out, const llm::Message &m) {
        if (m.role == QLatin1String("user")) {
            out->append(build_user(m));
            return;
        }
        QJsonObject o;
        o.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        o.insert(QStringLiteral("content"), assistant_plain_text(m));
        out->append(o);
    };

    QJsonArray out;
    for (int i = 0; i < history.size(); ++i) {
        const llm::Message &m = history.at(i);
        if (m.role != QLatin1String("user") || !user_message_has_plain_content(m) || i + 1 >= history.size())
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
 * @brief       构建不支持 DeepSeek 扩展的模型（如 deepseek-v4-pro）的消息数组
 *
 * 官方 /models 元数据标明 deepseek-v4-pro 输入模态只有 text：保留 document 文件块（服务端提取文本），
 * 跳过图片附件、思考块、服务端工具块与 latest_reminder 角色；助手回复只回传纯文本。
 *
 * @param[in]   {history} const QVector<llm::Message>& 历史消息
 * @param[in]   {current} const llm::Message& 本轮用户消息
 * @return      消息数组
 * @doxygen_sig_fp a412f92193f2b3a4
 */
QJsonArray DeepSeekAdapter::build_basic_messages(const QVector<llm::Message> &history, const llm::Message &current)
{
    auto build_user = [](const llm::Message &m) {
        QJsonObject obj;
        obj.insert(QStringLiteral("role"), QStringLiteral("user"));
        QJsonArray blocks;
        for (const auto &a : m.attachments) {
            if (!attachment_usable(a) || a.isImage)
                continue;
            QJsonObject source;
            source.insert(QStringLiteral("type"), QStringLiteral("file"));
            source.insert(QStringLiteral("file_id"), a.serverId);
            QJsonObject block;
            block.insert(QStringLiteral("type"), QStringLiteral("document"));
            block.insert(QStringLiteral("source"), source);
            blocks.append(block);
        }
        if (blocks.isEmpty()) {
            obj.insert(QStringLiteral("content"), m.text);
            return obj;
        }
        if (!m.text.isEmpty()) {
            QJsonObject tb;
            tb.insert(QStringLiteral("type"), QStringLiteral("text"));
            tb.insert(QStringLiteral("text"), m.text);
            blocks.append(tb);
        }
        obj.insert(QStringLiteral("content"), blocks);
        return obj;
    };

    QJsonArray out;
    for (int i = 0; i < history.size(); ++i) {
        const llm::Message &m = history.at(i);
        if (m.role != QLatin1String("user") || !user_message_has_basic_content(m) || i + 1 >= history.size())
            continue;
        const llm::Message &answer = history.at(i + 1);
        if (answer.role != QLatin1String("assistant") || !assistant_message_usable(answer))
            continue;
        out.append(build_user(m));
        QJsonObject assistant;
        assistant.insert(QStringLiteral("role"), QStringLiteral("assistant"));
        assistant.insert(QStringLiteral("content"), assistant_plain_text(answer));
        out.append(assistant);
        ++i;
    }
    out.append(build_user(current));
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
 * @brief       按协议构建请求体 JSON（DeepSeek / anthropic-messages / openai-completions）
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
    const QString model = request.model.isEmpty() ? QString::fromLatin1(APP_DEFAULT_MODEL) : request.model;
    const bool extended = supports_deepseek_extensions(model);
    body.insert(QStringLiteral("model"), model);
    body.insert(QStringLiteral("system"),
                request.system.isEmpty() ? default_system_prompt() : request.system);

    // 双保险：不支持扩展的模型（如 deepseek-v4-pro）即便调用方传入了带 latest_reminder 或图片块的 messages，
    // 也在此剔除（v4-pro 不支持 latest_reminder 角色与图片输入，仅支持文本与 document 文件块）
    QJsonArray messages = request.messages;
    if (!extended) {
        QJsonArray filtered;
        for (const QJsonValue &v : messages) {
            QJsonObject m = v.toObject();
            if (m.value(QStringLiteral("role")).toString() == QLatin1String("latest_reminder"))
                continue;
            const QJsonValue content = m.value(QStringLiteral("content"));
            if (content.isArray()) {
                QJsonArray blocks;
                for (const QJsonValue &bv : content.toArray()) {
                    if (bv.toObject().value(QStringLiteral("type")).toString() != QLatin1String("image"))
                        blocks.append(bv);
                }
                m.insert(QStringLiteral("content"),
                         blocks.isEmpty() ? QJsonValue(QString()) : QJsonValue(blocks));
            }
            filtered.append(m);
        }
        messages = filtered;
    }
    body.insert(QStringLiteral("messages"), messages);

    QJsonObject thinking;
    thinking.insert(QStringLiteral("type"),
                    request.thinking ? QStringLiteral("enabled") : QStringLiteral("disabled"));
    body.insert(QStringLiteral("thinking"), thinking);

    QJsonObject safety;
    safety.insert(QStringLiteral("level"), QStringLiteral("high"));
    body.insert(QStringLiteral("safety_check"), safety);

    // 官方服务端限制：deepseek-v4-pro 不支持 deepseek_read_url / deepseek_web_search 与 title 功能
    if (extended) {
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
    }

    body.insert(QStringLiteral("stream"), true);
    if (extended && request.titleEnabled) {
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
    // 不同网关使用不同的 request-id 响应头，按优先级依次回退（Qt 头名查询不区分大小写）
    static const char *const headers[] = {
        "request-id", "x-request-id", "x-ds-request-id", "x-deepseek-request-id",
    };
    for (const char *name : headers) {
        const QString id = QString::fromUtf8(m_reply->rawHeader(name));
        if (!id.isEmpty())
            return id;
    }
    return QString();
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
    process_raw_events(m_sse.feed(data));
}

/**
 * @brief       转换并分发一批原始 SSE 事件
 *
 * OpenAI 协议先经 m_openai 转换为 Messages 事件；每处理一条前检查 m_error_handled，
 * 确保已成功收尾或已失败的流不再处理后续事件。
 *
 * @param[in]   {events} const QVector<SseParser::Event>& 原始 SSE 事件列表
 * @return      none
 * @doxygen_sig_fp 04b97947368a6876
 */
void DeepSeekAdapter::process_raw_events(const QVector<SseParser::Event> &events)
{
    const bool openai = m_request.protocol == QLatin1String(protocol::kOpenAiCompletions);
    for (const SseParser::Event &ev : events) {
        if (m_error_handled)
            break;
        if (!openai) {
            handle_event(ev);
            continue;
        }
        // OpenAI 流先转换为 Messages 事件，再复用同一套翻译与统计
        const QVector<SseParser::Event> converted_list = m_openai.convert(ev);
        for (const SseParser::Event &converted : converted_list) {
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
    if (m_error_handled || event.type == QLatin1String("ping"))
        return;

    // 部分服务端不发 event: error 行，而是无名事件或普通事件里携带顶层 error 字段
    const QJsonDocument doc = QJsonDocument::fromJson(event.data.toUtf8());
    const bool has_error_key = doc.isObject() && doc.object().contains(QStringLiteral("error"));
    if (event.type == QLatin1String("error") || has_error_key) {
        llm::LlmError err;
        if (doc.isObject())
            err = llm::parse_sse_error_object(doc.object());
        else
            err = llm::make_error(llm::LlmErrorCode::Server, event.data);
        if (err.requestId.isEmpty())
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
        if (m_error_handled)
            break;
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

    // 收到 message_stop 立即收尾，不等 TCP 断开，避免长连接空等看门狗或被后续坏帧推翻
    if (m_got_stop && !m_error_handled)
        finish_success();
}

/**
 * @brief       收到 message_stop 后的幂等成功收尾
 *
 * 先置 m_error_handled 防止重入并断开回复信号，再按需发出 request_finished；
 * 空响应走 EmptyResponse 失败分支，重试前恢复 m_error_handled 且保持 m_busy 为 true。
 *
 * @return      none
 * @doxygen_sig_fp d3dcb8b746103d0b
 */
void DeepSeekAdapter::finish_success()
{
    if (m_error_handled)
        return;
    m_error_handled = true;
    m_idle_timer.stop();
    const QString cur_id = current_request_id();
    const QString req_id = cur_id.isEmpty() ? m_request_id : cur_id;
    // 断开信号并释放 m_reply：随后到达的 finished 信号不会再进入当前请求，也不会触发 abort 误判
    reset_reply();

    const QVector<llm::MessageBlock> blocks = m_translator.completed_blocks();
    if (m_translator.is_refused()) {
        set_busy(false);
        emit request_finished(blocks, QStringLiteral("refusal"), m_translator.usage(), m_title);
        return;
    }
    if (blocks.isEmpty()) {
        llm::LlmError err = llm::make_error(llm::LlmErrorCode::EmptyResponse);
        err.requestId = req_id;
        // handle_failure 内部据此判断是否调度重试；重试期间必须保持 m_busy == true
        m_error_handled = false;
        handle_failure(err, true);
        return;
    }

    QString stop_reason = m_translator.stop_reason();
    if (stop_reason.isEmpty())
        stop_reason = m_stop_reason;
    set_busy(false);
    emit request_finished(blocks, stop_reason, m_translator.usage(), m_title);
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
    m_sse.finish(); // 错误收尾时丢弃 SSE 残留状态，返回值无需处理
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
        // 当前回复已因 message_stop 或错误收尾释放时，不再触碰其状态，也不重复 deleteLater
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
    if (m_error_handled || reply != m_reply) {
        // process_sse_bytes 中可能已处理错误或 message_stop 并释放 reply
        return;
    }

    const AbortReason abort_reason = m_abort_reason;
    const int status = http_status;
    const QNetworkReply::NetworkError nerr = reply->error();
    const QString net_error_text = reply->errorString();
    const QString local_id = current_request_id();
    const QString req_id = local_id.isEmpty() ? m_request_id : local_id;

    if (abort_reason == AbortReason::None && status < 300 && nerr == QNetworkReply::NoError) {
        flush_eof_events();
        if (m_error_handled || reply != m_reply)
            return;
    } else {
        // 中止或 HTTP/网络错误路径不派发残留帧，只清理解析器缓冲
        m_sse.finish();
    }

    reset_reply();
    m_error_handled = true;
    handle_eof_result(abort_reason, status, nerr, net_error_text, req_id);
}

/**
 * @brief       正常 EOF 时补派发残留 SSE 事件并兜底结束 OpenAI 流
 *
 * 先处理 m_sse.finish() 补派的事件；OpenAI 协议若已收到 finish_reason 但未收到 [DONE]，
 * 再由 m_openai.finish() 补发 message_stop，任一步触发收尾则立即停止。
 *
 * @return      none
 * @doxygen_sig_fp c4e62178f19671f7
 */
void DeepSeekAdapter::flush_eof_events()
{
    process_raw_events(m_sse.finish());
    if (m_error_handled)
        return;
    if (m_request.protocol == QLatin1String(protocol::kOpenAiCompletions) && !m_got_stop) {
        const QVector<SseParser::Event> tail = m_openai.finish();
        for (const SseParser::Event &ev : tail) {
            if (m_error_handled)
                break;
            handle_event(ev);
        }
    }
}

/**
 * @brief       按 EOF 时的中止原因、状态码与翻译结果分发终态信号
 *
 * @param[in]   {abort_reason} AbortReason 中止原因
 * @param[in]   {status} int HTTP 状态码
 * @param[in]   {nerr} QNetworkReply::NetworkError 网络错误码
 * @param[in]   {net_error_text} const QString& 网络错误文本
 * @param[in]   {req_id} const QString& 请求 ID
 * @return      none
 * @doxygen_sig_fp c24f3b4c72114c5b
 */
void DeepSeekAdapter::handle_eof_result(AbortReason abort_reason, int status,
                                        QNetworkReply::NetworkError nerr,
                                        const QString &net_error_text, const QString &req_id)
{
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