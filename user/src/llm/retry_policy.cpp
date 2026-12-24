/**
 * @file        retry_policy.cpp
 * @brief       自动重试策略实现（指数退避与抖动）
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
#include "llm/retry_policy.h"

#include <QRandomGenerator>
#include <QtGlobal>
#include <cmath>

/**
 * @brief       判断当前错误是否应自动重试
 *
 * @param[in]   {error} const llm::LlmError& 统一错误对象
 * @param[in]   {attempt} int 当前重试次数
 * @param[in]   {hadOutput} bool 是否已输出内容
 * @return      操作是否成功
 * @doxygen_sig_fp 92c89afb85f11b6d
 */
bool RetryPolicy::should_retry(const llm::LlmError &error, int attempt, bool hadOutput) const
{
    if (hadOutput)
        return false;
    if (attempt >= maxRetries)
        return false;
    if (error.code == llm::LlmErrorCode::Aborted || error.code == llm::LlmErrorCode::None)
        return false;
    return llm::is_retryable_code(error.code);
}

/**
 * @brief       计算第 N 次重试的退避时间
 *
 * @param[in]   {attempt} int 当前重试次数
 * @param[in]   {jitterUnit} double 抖动单位值（[0,1]）
 * @return      整数结果
 * @doxygen_sig_fp 0c5dc0141a536363
 */
int RetryPolicy::delay_ms(int attempt, double jitterUnit) const
{
    if (attempt < 0)
        attempt = 0;
    double base = static_cast<double>(baseDelayMs);
    const int shift = qMin(attempt, 20);
    base *= static_cast<double>(1LL << shift);
    if (base > static_cast<double>(maxDelayMs))
        base = static_cast<double>(maxDelayMs);
    if (jitterUnit < 0.0)
        jitterUnit = QRandomGenerator::global()->generateDouble();
    jitterUnit = qBound(0.0, jitterUnit, 1.0);
    const double factor = 1.0 + (jitterUnit * 2.0 - 1.0) * jitterRatio;
    double result = base * factor;
    if (result < 0.0)
        result = 0.0;
    if (result > static_cast<double>(maxDelayMs))
        result = static_cast<double>(maxDelayMs);
    return static_cast<int>(std::llround(result));
}
