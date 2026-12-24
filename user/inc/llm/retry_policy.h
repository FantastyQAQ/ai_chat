/**
 * @file        retry_policy.h
 * @brief       自动重试策略接口声明（次数、退避与抖动）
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

#include "llm/llm_error.h"

class RetryPolicy {
public:
    int maxRetries = 5;
    int baseDelayMs = 500;
    int maxDelayMs = 10000;
    double jitterRatio = 0.1;

    /**
     * @brief       判断当前错误是否应自动重试
     *
     * @param[in]   {error} const llm::LlmError& 统一错误对象
     * @param[in]   {attempt} int 当前重试次数
     * @param[in]   {hadOutput} bool 是否已输出内容
     * @return      操作是否成功
     * @doxygen_sig_fp a04afb2cb0cc3b84
     */
    bool should_retry(const llm::LlmError &error, int attempt, bool hadOutput) const;

    /**
     * @brief       计算第 N 次重试的退避时间
     *
     * @param[in]   {attempt} int 当前重试次数
     * @param[in]   {jitterUnit} double 抖动单位值（[0,1]）
     * @return      整数结果
     * @doxygen_sig_fp b4585444b25a22ac
     */
    int delay_ms(int attempt, double jitterUnit = -1.0) const;
};
