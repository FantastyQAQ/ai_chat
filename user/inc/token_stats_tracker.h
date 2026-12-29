/**
 * @file        token_stats_tracker.h
 * @brief       实时 Token 统计追踪器与全会话统计 / Token 用量数据结构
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
#pragma once

#include "deepseek_tokenizer.h"

#include <QMetaType>
#include <QString>
#include <QVector>

/// 一次已结束步骤的结算统计
struct TokenStatsSettled {
    bool valid = false;          ///< 是否有可展示数据
    qint64 start_ms = 0;         ///< 请求开始墙钟毫秒
    qint64 end_ms = 0;           ///< 生成结束墙钟毫秒
    bool has_first_token = false;///< 是否已统计首字时间
    qint64 first_token_ms = 0;   ///< 首 token 到达墙钟毫秒
    bool has_actual = false;     ///< 是否有官方 usage 实际值
    qint64 actual_tokens = 0;    ///< 官方输出 token 数
    bool has_estimated = false;  ///< 是否有本地估算值
    double estimated_tokens = 0; ///< 本地整段估算输出 token 数
};

/// 全日志会话统计（对应 deepseek-harness 的 sessionStats）
struct SessionStatsTotals {
    int turns = 0;          ///< 计入已关闭步骤的轮次数
    int steps = 0;          ///< 已关闭步骤数
    qint64 llm_ms = 0;      ///< 模型墙钟耗时之和
    qint64 tool_ms = 0;     ///< 工具调用耗时之和
    qint64 ttft_ms = 0;     ///< 首 token 延迟之和
    int ttft_steps = 0;     ///< 有首 token 记录的步数
    qint64 decode_ms = 0;   ///< 解码墙钟耗时之和
    qint64 decode_tokens = 0; ///< 解码步的官方输出 token 之和
};

/// 全会话 token 用量（对应 deepseek-harness 的 tokenUsage）
struct TokenUsageTotals {
    qint64 uncached_input_tokens = 0; ///< 未缓存输入 token
    qint64 output_tokens = 0;         ///< 输出 token
    qint64 cache_read_tokens = 0;     ///< 缓存读取 token
    qint64 cache_write_tokens = 0;    ///< 缓存写入 token
};

/// 提供给界面渲染的实时快照
struct LiveTokenStatsSnapshot {
    bool generating = false;       ///< 当前步骤是否仍在生成
    bool has_active = false;       ///< 是否存在活跃步骤
    qint64 step_start_ms = 0;      ///< 活跃步骤开始墙钟毫秒
    bool has_first_token = false;  ///< 活跃步骤是否已出首字
    qint64 first_token_delay_ms = 0; ///< 活跃步骤精确首字延迟
    bool has_output = false;       ///< 当前步骤是否有输出 token 读数
    double output_tokens = 0;      ///< 当前步骤输出 token（估算或官方）
    bool exact = false;            ///< output_tokens 是否为官方 usage 实际值
    bool has_rate = false;         ///< 是否有实时速度样本
    double rate = 0;               ///< 实时速度 tok/s
    qint64 stall_ms = 0;           ///< 当前步骤累计停顿毫秒
    qint64 elapsed_ms = 0;         ///< 当前步骤已流逝毫秒
    bool has_avg = false;          ///< 是否有平均速度
    double avg_tps = 0;            ///< 当前步骤全程平均 tok/s
    TokenStatsSettled last_settled;///< 上次已结算步骤统计
    SessionStatsTotals session_stats; ///< 当前会话全日志统计
    TokenUsageTotals token_usage;     ///< 当前会话 token 用量
};

/// 一次模型输出增量：正文 / 思考 / 工具调用参数
struct TokenStatsDelta {
    enum class Kind { Text, Reasoning, ToolCall };
    Kind kind = Kind::Text;
    QString id;   ///< 工具调用 ID（仅 ToolCall）
    QString name; ///< 工具名（仅 ToolCall）
    QString text; ///< 增量文本
};

Q_DECLARE_METATYPE(LiveTokenStatsSnapshot)

/// 单会话实时 token 统计追踪器（滑动窗口速率、增量 BPE、DSML 还原与结算）
class TokenStatsTracker {
public:
    /**
     * @brief       构造实时 token 统计追踪器
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 1607abc731a35114
     */
    TokenStatsTracker();

    /**
     * @brief       开始一个新步骤并重置活跃统计
     *
     * @param[in]   {now_ms} qint64 当前墙钟毫秒
     * @return      none
     * @doxygen_sig_fp b8f62e947f17e302
     */
    void begin_step(qint64 now_ms);

    /**
     * @brief       折叠一条输出增量
     *
     * @param[in]   {delta} const TokenStatsDelta& 增量数据
     * @param[in]   {now_ms} qint64 到达墙钟毫秒
     * @return      none
     * @doxygen_sig_fp e3d6fb04a060ff8a
     */
    void fold_delta(const TokenStatsDelta &delta, qint64 now_ms);

    /**
     * @brief       折叠官方 usage 输出 token 数
     *
     * @param[in]   {output_tokens} qint64 官方 output tokens
     * @return      none
     * @doxygen_sig_fp 0437024aec52e38a
     */
    void fold_usage(qint64 output_tokens);

    /**
     * @brief       结束当前步骤并冻结结算统计
     *
     * @param[in]   {now_ms} qint64 结束墙钟毫秒
     * @return      none
     * @doxygen_sig_fp 52e22ee6bfbfd028
     */
    void end_step(qint64 now_ms);

    /**
     * @brief       丢弃当前活跃步骤（不更新上次结算）
     *
     * @return      none
     * @doxygen_sig_fp fb2d8822dc0a33d9
     */
    void reset_active();

    /**
     * @brief       按当前时刻生成界面快照（同时裁剪过期窗口样本）
     *
     * @param[in]   {now_ms} qint64 当前墙钟毫秒
     * @return      实时快照
     * @doxygen_sig_fp 8ae7639989704c00
     */
    LiveTokenStatsSnapshot snapshot(qint64 now_ms);

    /**
     * @brief       读取上次已结算统计
     *
     * @return      结算统计
     * @doxygen_sig_fp e8c5ce2c4aefcf49
     */
    TokenStatsSettled last_settled() const { return m_last_settled; }

    /**
     * @brief       写入上次已结算统计（用于切换会话时恢复）
     *
     * @param[in]   {settled} const TokenStatsSettled& 结算统计
     * @return      none
     * @doxygen_sig_fp 95cd0001f9162b6b
     */
    void set_last_settled(const TokenStatsSettled &settled) { m_last_settled = settled; }

    /**
     * @brief       判断当前是否有活跃步骤
     *
     * @return      是否有活跃步骤
     * @doxygen_sig_fp 2307d9e35bff0fc2
     */
    bool has_active_step() const { return m_active_streams > 0; }

    /**
     * @brief       判断当前活跃步骤是否已产生输出或 usage
     *
     * @return      是否已有可结算数据
     * @doxygen_sig_fp 6f39cce9854b2169
     */
    bool active_has_output() const { return m_first_sample_at > 0 || m_has_usage; }

private:
    struct Sample {
        qint64 time = 0;
        double tokens = 0;
    };

    /**
     * @brief       重置当前活跃步骤的全部状态
     *
     * @param[in]   {now_ms} qint64 步骤开始墙钟毫秒
     * @return      none
     * @doxygen_sig_fp 1275e32d008b09dd
     */
    void reset_step_state(qint64 now_ms);

    /**
     * @brief       在结算前把 DSML 容器闭标签补入增量分词流
     *
     * @return      none
     * @doxygen_sig_fp f8ed9850067c4c19
     */
    void flush_dsml_close();

    TokenIncrementalState m_inc;
    DsmlToolCallFormatter m_dsml;
    QVector<Sample> m_samples;
    qint64 m_step_start_at = 0;
    qint64 m_stall_ms = 0;
    qint64 m_last_sample_at = 0;
    qint64 m_first_sample_at = 0;
    int m_active_streams = 0;
    bool m_seen_reasoning = false;
    bool m_think_closed = false;
    double m_total_tokens = 0;
    bool m_has_usage = false;
    qint64 m_usage_output_tokens = 0;
    TokenStatsSettled m_last_settled;
};
