/**
 * @file        llm_error.h
 * @brief       LLM 统一错误码与错误对象定义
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
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QMetaType>
#include <QString>

namespace llm {

enum class LlmErrorCode {
    None,
    Auth,
    Quota,
    RateLimit,
    ContextWindowExceeded,
    InvalidRequest,
    Server,
    HttpError,
    Timeout,
    Transport,
    Aborted,
    MalformedResponse,
    StreamClosed,
    ContentRefused,
    EmptyResponse,
    FileError,
    Unknown
};

/// 统一错误对象（对应 harness 的 LlmError）
struct LlmError {
    LlmErrorCode code = LlmErrorCode::Unknown;
    int httpStatus = 0;
    QString message;
    QString requestId;
    QString rawType;
    bool fileRelated = false;
};

/**
 * @brief       将错误码转为协议字符串
 *
 * @param[in]   {code} LlmErrorCode 错误码或错误说明
 * @return      字符串结果
 * @doxygen_sig_fp 6d1829e48bdb0a4a
 */
QString error_code_name(LlmErrorCode code);
/**
 * @brief       将协议错误名转为错误码
 *
 * @param[in]   {name} const QString& 名称
 * @return      结果
 * @doxygen_sig_fp 92235a3bc85c70fa
 */
LlmErrorCode error_code_from_name(const QString &name);
/**
 * @brief       判断错误码是否允许自动重试
 *
 * @param[in]   {code} LlmErrorCode 错误码或错误说明
 * @return      判断结果
 * @doxygen_sig_fp 4bfed3240343c79f
 */
bool is_retryable_code(LlmErrorCode code);
/**
 * @brief       将错误对象转为用户可读提示
 *
 * @param[in]   {error} const LlmError& 统一错误对象
 * @return      字符串结果
 * @doxygen_sig_fp bead28b462fbafc7
 */
QString error_user_message(const LlmError &error);

/**
 * @brief       构造统一错误对象
 *
 * @param[in]   {code} LlmErrorCode 错误码或错误说明
 * @param[in]   {message} const QString& 提示文本
 * @param[in]   {httpStatus} int 数值参数
 * @return      结果
 * @doxygen_sig_fp 132c922156f4f479
 */
LlmError make_error(LlmErrorCode code, const QString &message = QString(), int httpStatus = 0);
/**
 * @brief       按 HTTP 状态与响应体分类错误
 *
 * @param[in]   {status} int HTTP 状态码
 * @param[in]   {body} const QByteArray& 响应体字节
 * @param[in]   {requestId} const QString& 请求 ID
 * @return      结果
 * @doxygen_sig_fp 8c3eac4851346aeb
 */
LlmError classify_http_error(int status, const QByteArray &body, const QString &requestId = QString());
/**
 * @brief       按网络错误码分类错误
 *
 * @param[in]   {err} int 错误码
 * @return      结果
 * @doxygen_sig_fp 331359a31b08692b
 */
LlmError classify_network_error(int err);
/**
 * @brief       从 SSE 错误对象解析统一错误
 *
 * @param[in]   {obj} const QJsonObject& JSON 对象
 * @return      结果
 * @doxygen_sig_fp 88e8aaae9fcf7a79
 */
LlmError parse_sse_error_object(const QJsonObject &obj);

} // namespace llm

Q_DECLARE_METATYPE(llm::LlmError)
