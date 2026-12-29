/**
 * @file        token_stats_tracker.cpp
 * @brief       实时 Token 统计追踪器实现（移植自 dsh-live-token-stats 插件）
 * @author      lch
 * @version     1.0
 * @date        20261229
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261229    <td>1.0       <td>lch       <td>创建（移植自 dsh-live-token-stats 插件）
 * </table>
 */
#include "token_stats_tracker.h"

#include <algorithm>

namespace {

const qint64 kRateWindowMs = 3000; ///< 实时 TPS 滑动窗口毫秒数
const qint64 kStallGraceMs = 300;  ///< 相邻增量达到该间隔才计入停顿

} // namespace

/**
 * @brief       构造实时 token 统计追踪器
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 256ff12513462806
 */
TokenStatsTracker::TokenStatsTracker() = default;

/**
 * @brief       重置当前活跃步骤的全部状态
 *
 * @param[in]   {now_ms} qint64 步骤开始墙钟毫秒
 * @return      none
 * @doxygen_sig_fp b4a3102c874c73ff
 */
void TokenStatsTracker::reset_step_state(qint64 now_ms)
{
    m_inc = TokenIncrementalState();
    m_dsml.reset();
    m_samples.clear();
    m_step_start_at = now_ms;
    m_stall_ms = 0;
    m_last_sample_at = 0;
    m_first_sample_at = 0;
    m_seen_reasoning = false;
    m_think_closed = false;
    m_total_tokens = 0;
    m_has_usage = false;
    m_usage_output_tokens = 0;
}

/**
 * @brief       开始一个新步骤并重置活跃统计
 *
 * @param[in]   {now_ms} qint64 当前墙钟毫秒
 * @return      none
 * @doxygen_sig_fp 0a656fee6e6c3808
 */
void TokenStatsTracker::begin_step(qint64 now_ms)
{
    reset_step_state(now_ms);
    m_active_streams = 1;
}

/**
 * @brief       折叠一条输出增量
 *
 * @param[in]   {delta} const TokenStatsDelta& 增量数据
 * @param[in]   {now_ms} qint64 到达墙钟毫秒
 * @return      none
 * @doxygen_sig_fp 507869c6fb92b789
 */
void TokenStatsTracker::fold_delta(const TokenStatsDelta &delta, qint64 now_ms)
{
    if (m_active_streams <= 0)
        return;
    // 把正文/思考/工具调用片段统一折叠为同一条 BPE 分词流，并在思考结束、工具触发处补 </think>
    QString feed_text;
    if (delta.kind == TokenStatsDelta::Kind::ToolCall) {
        if (delta.text.isEmpty() && delta.name.isEmpty())
            return;
        const QString piece = m_dsml.feed(delta.id, delta.name, delta.text);
        if (piece.isEmpty())
            return;
        if (m_seen_reasoning && !m_think_closed) {
            m_think_closed = true;
            feed_text = QStringLiteral("</think>") + piece;
        } else {
            feed_text = piece;
        }
    } else {
        if (delta.text.isEmpty())
            return;
        if (delta.kind == TokenStatsDelta::Kind::Reasoning) {
            m_seen_reasoning = true;
            feed_text = delta.text;
        } else if (m_seen_reasoning && !m_think_closed) {
            m_think_closed = true;
            feed_text = QStringLiteral("</think>") + delta.text;
        } else {
            feed_text = delta.text;
        }
    }
    if (feed_text.isEmpty())
        return;
    // 相邻增量间隔达到阈值才计为停顿，整个间隔计入累计停顿
    if (m_last_sample_at > 0 && now_ms - m_last_sample_at >= kStallGraceMs)
        m_stall_ms += now_ms - m_last_sample_at;

    const DeepSeekTokenizer &tokenizer = DeepSeekTokenizer::instance();
    const int before = tokenizer.incremental_total(m_inc);
    const TokenIncrementalResult fed = tokenizer.incremental_feed(m_inc, feed_text);
    m_inc = fed.state;
    const int after = tokenizer.incremental_total(m_inc);
    const double added = static_cast<double>(after - before);
    if (m_first_sample_at == 0)
        m_first_sample_at = now_ms;
    m_total_tokens += added;
    m_samples.append({now_ms, added});
    m_last_sample_at = now_ms;
}

/**
 * @brief       在结算前把 DSML 容器闭标签补入增量分词流
 *
 * @return      none
 * @doxygen_sig_fp 7416919a7e8dd4ed
 */
void TokenStatsTracker::flush_dsml_close()
{
    const QString tail = m_dsml.close_container();
    if (tail.isEmpty())
        return;
    const DeepSeekTokenizer &tokenizer = DeepSeekTokenizer::instance();
    const int before = tokenizer.incremental_total(m_inc);
    const TokenIncrementalResult fed = tokenizer.incremental_feed(m_inc, tail);
    m_inc = fed.state;
    m_total_tokens += static_cast<double>(tokenizer.incremental_total(m_inc) - before);
}

/**
 * @brief       折叠官方 usage 输出 token 数
 *
 * @param[in]   {output_tokens} qint64 官方 output tokens
 * @return      none
 * @doxygen_sig_fp 8cb98b6f3fd278e3
 */
void TokenStatsTracker::fold_usage(qint64 output_tokens)
{
    flush_dsml_close();
    m_has_usage = true;
    m_usage_output_tokens = output_tokens;
}

/**
 * @brief       结束当前步骤并冻结结算统计
 *
 * @param[in]   {now_ms} qint64 结束墙钟毫秒
 * @return      none
 * @doxygen_sig_fp 4b1b5f6689a1bb7a
 */
void TokenStatsTracker::end_step(qint64 now_ms)
{
    if (m_active_streams <= 0) {
        reset_active();
        return;
    }
    m_active_streams = 0;
    flush_dsml_close();
    // 没有任何输出样本且无 usage 的失败/空步骤不覆盖上次结算
    if (m_first_sample_at > 0 || m_has_usage) {
        TokenStatsSettled settled;
        settled.valid = true;
        settled.start_ms = m_step_start_at;
        settled.end_ms = now_ms;
        settled.has_first_token = m_first_sample_at > 0;
        settled.first_token_ms = m_first_sample_at;
        settled.has_actual = m_has_usage;
        settled.actual_tokens = m_usage_output_tokens;
        settled.has_estimated = true;
        settled.estimated_tokens = m_total_tokens;
        m_last_settled = settled;
    }
    reset_active();
}

/**
 * @brief       丢弃当前活跃步骤（不更新上次结算）
 *
 * @return      none
 * @doxygen_sig_fp a75e270f0c4ae487
 */
void TokenStatsTracker::reset_active()
{
    m_active_streams = 0;
    m_samples.clear();
    m_inc = TokenIncrementalState();
    m_dsml.reset();
    m_step_start_at = 0;
    m_stall_ms = 0;
    m_last_sample_at = 0;
    m_first_sample_at = 0;
    m_seen_reasoning = false;
    m_think_closed = false;
    m_total_tokens = 0;
    m_has_usage = false;
    m_usage_output_tokens = 0;
}

/**
 * @brief       按当前时刻生成界面快照（同时裁剪过期窗口样本）
 *
 * @param[in]   {now_ms} qint64 当前墙钟毫秒
 * @return      实时快照
 * @doxygen_sig_fp 039fcfb45e9d5f08
 */
LiveTokenStatsSnapshot TokenStatsTracker::snapshot(qint64 now_ms)
{
    LiveTokenStatsSnapshot snap;
    snap.last_settled = m_last_settled;
    const bool active = m_active_streams > 0;
    snap.generating = active;
    snap.has_active = active;
    if (!active)
        return snap;
    snap.step_start_ms = m_step_start_at;
    const qint64 idle_ms = (m_last_sample_at > 0) ? std::max<qint64>(0, now_ms - m_last_sample_at) : 0;
    snap.stall_ms = m_stall_ms + (idle_ms >= kStallGraceMs ? idle_ms : 0);
    // 超窗样本滑出窗口，长停顿后窗口内不再有样本
    const qint64 cutoff = now_ms - kRateWindowMs;
    while (!m_samples.isEmpty() && m_samples.first().time < cutoff)
        m_samples.removeFirst();
    if (!m_samples.isEmpty()) {
        const qint64 elapsed = (m_step_start_at > 0) ? std::max<qint64>(0, now_ms - m_step_start_at)
                                                    : (now_ms - m_samples.first().time);
        const qint64 span = std::max<qint64>(50, std::min(elapsed, kRateWindowMs));
        double sum = 0;
        for (const Sample &s : m_samples)
            sum += s.tokens;
        snap.has_rate = true;
        snap.rate = sum / (static_cast<double>(span) / 1000.0);
    }
    const double output = m_has_usage ? static_cast<double>(m_usage_output_tokens) : m_total_tokens;
    snap.has_output = true;
    snap.output_tokens = output;
    snap.exact = m_has_usage;
    snap.elapsed_ms = (m_step_start_at > 0) ? std::max<qint64>(0, now_ms - m_step_start_at) : 0;
    if (m_first_sample_at > 0 && m_step_start_at > 0) {
        snap.has_first_token = true;
        snap.first_token_delay_ms = std::max<qint64>(0, m_first_sample_at - m_step_start_at);
    }
    if (snap.elapsed_ms > 0 && output > 0) {
        snap.has_avg = true;
        snap.avg_tps = output / (static_cast<double>(snap.elapsed_ms) / 1000.0);
    }
    return snap;
}
