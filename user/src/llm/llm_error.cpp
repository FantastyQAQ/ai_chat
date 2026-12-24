/**
 * @file        llm_error.cpp
 * @brief       LLM 统一错误码与错误对象实现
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
#include "llm/llm_error.h"

#include <QJsonDocument>
#include <QJsonValue>
#include <QNetworkReply>
#include <QRegularExpression>

namespace llm {

/**
 * @brief       将错误码转为协议字符串
 *
 * @param[in]   {code} LlmErrorCode 错误码或错误说明
 * @return      字符串结果
 * @doxygen_sig_fp 6d1829e48bdb0a4a
 */
QString error_code_name(LlmErrorCode code)
{
    switch (code) {
    case LlmErrorCode::None: return QStringLiteral("NONE");
    case LlmErrorCode::Auth: return QStringLiteral("AUTH");
    case LlmErrorCode::Quota: return QStringLiteral("QUOTA");
    case LlmErrorCode::RateLimit: return QStringLiteral("RATE_LIMIT");
    case LlmErrorCode::ContextWindowExceeded: return QStringLiteral("CONTEXT_WINDOW_EXCEEDED");
    case LlmErrorCode::InvalidRequest: return QStringLiteral("INVALID_REQUEST");
    case LlmErrorCode::Server: return QStringLiteral("SERVER");
    case LlmErrorCode::HttpError: return QStringLiteral("HTTP_ERROR");
    case LlmErrorCode::Timeout: return QStringLiteral("TIMEOUT");
    case LlmErrorCode::Transport: return QStringLiteral("TRANSPORT");
    case LlmErrorCode::Aborted: return QStringLiteral("ABORTED");
    case LlmErrorCode::MalformedResponse: return QStringLiteral("MALFORMED_RESPONSE");
    case LlmErrorCode::StreamClosed: return QStringLiteral("STREAM_CLOSED");
    case LlmErrorCode::ContentRefused: return QStringLiteral("CONTENT_REFUSED");
    case LlmErrorCode::EmptyResponse: return QStringLiteral("EMPTY_RESPONSE");
    case LlmErrorCode::FileError: return QStringLiteral("FILE_ERROR");
    case LlmErrorCode::Unknown: return QStringLiteral("UNKNOWN");
    }
    return QStringLiteral("UNKNOWN");
}

/**
 * @brief       将协议错误名转为错误码
 *
 * @param[in]   {name} const QString& 名称
 * @return      结果
 * @doxygen_sig_fp 92235a3bc85c70fa
 */
LlmErrorCode error_code_from_name(const QString &name)
{
    const QString n = name.trimmed().toUpper();
    if (n == QLatin1String("AUTH")) return LlmErrorCode::Auth;
    if (n == QLatin1String("QUOTA")) return LlmErrorCode::Quota;
    if (n == QLatin1String("RATE_LIMIT")) return LlmErrorCode::RateLimit;
    if (n == QLatin1String("CONTEXT_WINDOW_EXCEEDED")) return LlmErrorCode::ContextWindowExceeded;
    if (n == QLatin1String("INVALID_REQUEST")) return LlmErrorCode::InvalidRequest;
    if (n == QLatin1String("SERVER")) return LlmErrorCode::Server;
    if (n == QLatin1String("TIMEOUT")) return LlmErrorCode::Timeout;
    if (n == QLatin1String("TRANSPORT")) return LlmErrorCode::Transport;
    if (n == QLatin1String("ABORTED")) return LlmErrorCode::Aborted;
    if (n == QLatin1String("MALFORMED_RESPONSE")) return LlmErrorCode::MalformedResponse;
    if (n == QLatin1String("STREAM_CLOSED")) return LlmErrorCode::StreamClosed;
    if (n == QLatin1String("CONTENT_REFUSED")) return LlmErrorCode::ContentRefused;
    if (n == QLatin1String("EMPTY_RESPONSE")) return LlmErrorCode::EmptyResponse;
    if (n == QLatin1String("FILE_ERROR")) return LlmErrorCode::FileError;
    return LlmErrorCode::Unknown;
}

/**
 * @brief       判断错误码是否允许自动重试
 *
 * @param[in]   {code} LlmErrorCode 错误码或错误说明
 * @return      判断结果
 * @doxygen_sig_fp 4bfed3240343c79f
 */
bool is_retryable_code(LlmErrorCode code)
{
    switch (code) {
    case LlmErrorCode::RateLimit:
    case LlmErrorCode::Server:
    case LlmErrorCode::Timeout:
    case LlmErrorCode::Transport:
    case LlmErrorCode::StreamClosed:
        return true;
    default:
        return false;
    }
}

/**
 * @brief       将错误对象转为用户可读提示
 *
 * @param[in]   {error} const LlmError& 统一错误对象
 * @return      字符串结果
 * @doxygen_sig_fp bead28b462fbafc7
 */
QString error_user_message(const LlmError &error)
{
    QString base;
    switch (error.code) {
    case LlmErrorCode::Auth:
        base = QStringLiteral("API Key 无效或无权访问，请在设置中检查。");
        break;
    case LlmErrorCode::Quota:
        base = QStringLiteral("账户额度不足或已超出配额。");
        break;
    case LlmErrorCode::RateLimit:
        base = QStringLiteral("请求过于频繁，请稍后重试。");
        break;
    case LlmErrorCode::ContextWindowExceeded:
        base = QStringLiteral("对话内容超出模型上下文长度，请新建会话或减少附件。");
        break;
    case LlmErrorCode::InvalidRequest:
        base = QStringLiteral("请求参数无效。");
        break;
    case LlmErrorCode::Server:
        base = QStringLiteral("服务端暂时不可用，请稍后重试。");
        break;
    case LlmErrorCode::HttpError:
        base = QStringLiteral("请求失败（HTTP %1）。").arg(error.httpStatus);
        break;
    case LlmErrorCode::Timeout:
        base = QStringLiteral("请求超时，服务器长时间未响应。");
        break;
    case LlmErrorCode::Transport:
        base = QStringLiteral("网络连接失败，请检查网络后重试。");
        break;
    case LlmErrorCode::Aborted:
        base = QStringLiteral("已停止生成。");
        break;
    case LlmErrorCode::MalformedResponse:
        base = QStringLiteral("服务端返回了无法解析的数据。");
        break;
    case LlmErrorCode::StreamClosed:
        base = QStringLiteral("响应流意外中断。");
        break;
    case LlmErrorCode::ContentRefused:
        base = QStringLiteral("模型拒绝回答该请求。");
        break;
    case LlmErrorCode::EmptyResponse:
        base = QStringLiteral("服务端返回了空响应。");
        break;
    case LlmErrorCode::FileError:
        base = QStringLiteral("附件处理失败，请重新上传。");
        break;
    default:
        base = QStringLiteral("请求失败。");
        break;
    }
    if (!error.message.isEmpty() && error.code != LlmErrorCode::Aborted)
        base += QStringLiteral(" ") + error.message;
    if (!error.requestId.isEmpty())
        base += QStringLiteral("（request-id: %1）").arg(error.requestId);
    return base;
}

/**
 * @brief       构造统一错误对象
 *
 * @param[in]   {code} LlmErrorCode 错误码或错误说明
 * @param[in]   {message} const QString& 提示文本
 * @param[in]   {httpStatus} int 数值参数
 * @return      结果
 * @doxygen_sig_fp 40d4404c2c773e51
 */
LlmError make_error(LlmErrorCode code, const QString &message, int httpStatus)
{
    LlmError e;
    e.code = code;
    e.message = message;
    e.httpStatus = httpStatus;
    return e;
}

/**
 * @brief       提取错误消息
 *
 * @param[in]   {obj} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp b16b3e7704303fad
 */
static QString extract_error_message(const QJsonObject &obj)
{
    const QJsonValue errVal = obj.value(QStringLiteral("error"));
    if (errVal.isObject()) {
        const QJsonObject err = errVal.toObject();
        const QString msg = err.value(QStringLiteral("message")).toString();
        if (!msg.isEmpty())
            return msg;
        return err.value(QStringLiteral("type")).toString();
    }
    if (errVal.isString())
        return errVal.toString();
    return obj.value(QStringLiteral("message")).toString(obj.value(QStringLiteral("detail")).toString());
}

/**
 * @brief       按 HTTP 状态与响应体分类错误
 *
 * @param[in]   {status} int HTTP 状态码
 * @param[in]   {body} const QByteArray& 响应体字节
 * @param[in]   {requestId} const QString& 请求 ID
 * @return      结果
 * @doxygen_sig_fp 2148698219730155
 */
LlmError classify_http_error(int status, const QByteArray &body, const QString &requestId)
{
    LlmError e;
    e.httpStatus = status;
    e.requestId = requestId;

    QJsonObject obj;
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (doc.isObject())
        obj = doc.object();

    QString rawType;
    QString msg;
    if (obj.contains(QStringLiteral("error"))) {
        const QJsonValue ev = obj.value(QStringLiteral("error"));
        if (ev.isObject()) {
            rawType = ev.toObject().value(QStringLiteral("type")).toString();
            msg = ev.toObject().value(QStringLiteral("message")).toString();
        } else if (ev.isString()) {
            msg = ev.toString();
        }
    }
    if (msg.isEmpty())
        msg = extract_error_message(obj);
    if (msg.isEmpty())
        msg = QString::fromUtf8(body.left(500)).trimmed();

    e.rawType = rawType;
    e.message = msg;

    const QString lower = (rawType + QLatin1Char(' ') + msg).toLower();
    const bool quotaText = lower.contains(QStringLiteral("quota"))
        || lower.contains(QStringLiteral("insufficient"))
        || lower.contains(QStringLiteral("余额"))
        || lower.contains(QStringLiteral("额度"));
    const bool contextText = lower.contains(QStringLiteral("context length"))
        || lower.contains(QStringLiteral("context window"))
        || lower.contains(QStringLiteral("maximum context"))
        || lower.contains(QStringLiteral("too many tokens"))
        || lower.contains(QStringLiteral("prompt is too long"))
        || lower.contains(QStringLiteral("上下文"));
    const bool authType = rawType.contains(QStringLiteral("authentication"), Qt::CaseInsensitive)
        || rawType.contains(QStringLiteral("permission"), Qt::CaseInsensitive);
    const bool serverType = rawType.contains(QStringLiteral("api_error"), Qt::CaseInsensitive)
        || rawType.contains(QStringLiteral("overloaded"), Qt::CaseInsensitive)
        || rawType.contains(QStringLiteral("server_error"), Qt::CaseInsensitive);
    const bool fileText = lower.contains(QStringLiteral("file_id"))
        || lower.contains(QStringLiteral("file id"))
        || lower.contains(QStringLiteral("file not found"))
        || lower.contains(QStringLiteral("document"))
        || lower.contains(QStringLiteral("file"));

    if (status == 401 || status == 403 || authType) {
        e.code = LlmErrorCode::Auth;
    } else if (status == 402 || quotaText) {
        e.code = LlmErrorCode::Quota;
    } else if (status == 429) {
        e.code = LlmErrorCode::RateLimit;
    } else if (contextText) {
        e.code = LlmErrorCode::ContextWindowExceeded;
    } else if (status == 400 || status == 413) {
        e.code = fileText ? LlmErrorCode::FileError : LlmErrorCode::InvalidRequest;
    } else if (status >= 500 || serverType) {
        e.code = LlmErrorCode::Server;
    } else if (fileText && (status == 404 || status == 422)) {
        e.code = LlmErrorCode::FileError;
    } else {
        e.code = LlmErrorCode::HttpError;
    }
    e.fileRelated = fileText;
    return e;
}

/**
 * @brief       按网络错误码分类错误
 *
 * @param[in]   {err} int 错误码
 * @return      结果
 * @doxygen_sig_fp 331359a31b08692b
 */
LlmError classify_network_error(int err)
{
    LlmError e;
    if (err == QNetworkReply::TimeoutError) {
        e.code = LlmErrorCode::Timeout;
    } else if (err == QNetworkReply::OperationCanceledError) {
        e.code = LlmErrorCode::Aborted;
    } else {
        e.code = LlmErrorCode::Transport;
    }
    return e;
}

/**
 * @brief       从 SSE 错误对象解析统一错误
 *
 * @param[in]   {obj} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp 88e8aaae9fcf7a79
 */
LlmError parse_sse_error_object(const QJsonObject &obj)
{
    LlmError e;
    const QJsonValue errVal = obj.value(QStringLiteral("error"));
    QJsonObject errObj;
    if (errVal.isObject())
        errObj = errVal.toObject();
    else
        errObj = obj;
    e.rawType = errObj.value(QStringLiteral("type")).toString();
    e.message = errObj.value(QStringLiteral("message")).toString();
    const QString lower = (e.rawType + QLatin1Char(' ') + e.message).toLower();
    if (e.rawType.contains(QStringLiteral("overloaded"), Qt::CaseInsensitive)
        || e.rawType.contains(QStringLiteral("api_error"), Qt::CaseInsensitive)
        || e.rawType.contains(QStringLiteral("server_error"), Qt::CaseInsensitive))
        e.code = LlmErrorCode::Server;
    else if (e.rawType.contains(QStringLiteral("rate_limit"), Qt::CaseInsensitive))
        e.code = LlmErrorCode::RateLimit;
    else if (e.rawType.contains(QStringLiteral("authentication"), Qt::CaseInsensitive))
        e.code = LlmErrorCode::Auth;
    else if (lower.contains(QStringLiteral("context")))
        e.code = LlmErrorCode::ContextWindowExceeded;
    else
        e.code = LlmErrorCode::Server;
    return e;
}

} // namespace llm
