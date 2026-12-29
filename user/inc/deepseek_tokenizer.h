/**
 * @file        deepseek_tokenizer.h
 * @brief       DeepSeek V4 字节级 BPE 分词、增量统计、JSON 反转义与 DSML 工具调用还原接口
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

#include <QHash>
#include <QString>
#include <QVector>

#include <memory>

/// 流式 JSON 反转义状态
struct TokenUnescapeState {
    QString tail; ///< 尚未凑齐的转义尾部
};

/// 增量 BPE 切分状态
struct TokenIncrementalState {
    QString buffer;  ///< 尚未结算的尾段文本
    int counted = 0; ///< 已结算 token 数
};

/// 增量喂入结果
struct TokenIncrementalResult {
    TokenIncrementalState state; ///< 新状态
    int added = 0;               ///< 本次新增结算 token 数
};

/// DeepSeek V4 字节级 BPE 分词器（只统计 token 数，数据来自内置词表资源）
class DeepSeekTokenizer {
public:
    /**
     * @brief       获取全局分词器单例（首次调用加载内置词表）
     *
     * @return      分词器引用
     * @doxygen_sig_fp 091ccef5cbb0af03
     */
    static const DeepSeekTokenizer &instance();

    /**
     * @brief       析构 DeepSeekTokenizer 对象
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp bf3930abf95f4be3
     */
    ~DeepSeekTokenizer();

    /**
     * @brief       统计任意文本的 token 数（含 added tokens 最长前缀匹配）
     *
     * @param[in]   {text} const QString& 待切分文本
     * @return      token 数量
     * @doxygen_sig_fp 69465946ef31f051
     */
    int token_count(const QString &text) const;

    /**
     * @brief       计算增量切分状态当前的绝对 token 数
     *
     * @param[in]   {state} const TokenIncrementalState& 增量状态
     * @return      token 数量
     * @doxygen_sig_fp 12bf44cb8774164b
     */
    int incremental_total(const TokenIncrementalState &state) const;

    /**
     * @brief       向增量状态喂入一段文本并返回新状态与本次新增 token 数
     *
     * @param[in]   {state} const TokenIncrementalState& 原状态
     * @param[in]   {text} const QString& 新增文本
     * @return      包含新状态与新增 token 数的结果
     * @doxygen_sig_fp b6d66b269a1977c3
     */
    TokenIncrementalResult incremental_feed(const TokenIncrementalState &state, const QString &text) const;

private:
    /**
     * @brief       构造分词器并加载内置词表资源
     *
     * @param[in]   {resource_path} const QString& const QString& 词表资源路径
     * @return      none
     * @doxygen_sig_fp 10d9295e090f42cf
     */
    explicit DeepSeekTokenizer(const QString &resource_path);

    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

/**
 * @brief       流式反转义 JSON 字符串片段（处理跨帧悬空转义尾部）
 *
 * @param[in,out] {state} TokenUnescapeState* 反转义状态
 * @param[in]   {fragment} const QString& 新增片段
 * @return      本次可立即输出的文本
 * @doxygen_sig_fp cfc357cf7976f686
 */
QString unescape_feed(TokenUnescapeState *state, const QString &fragment);

/// DeepSeek DSML 工具调用协议的流式纯文本还原器
class DsmlToolCallFormatter {
public:
    /**
     * @brief       构造 DSML 工具调用流式还原器
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 65286bd7f492db22
     */
    DsmlToolCallFormatter();
    /**
     * @brief       析构 DsmlToolCallFormatter 对象
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 3a270c1777f9165d
     */
    ~DsmlToolCallFormatter();
    /**
     * @brief       禁用拷贝构造
     *
     * @param[in]   {&} const DsmlToolCallFormatter
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp acbcd237edcffea5
     */
    DsmlToolCallFormatter(const DsmlToolCallFormatter &) = delete;
    /**
     * @brief       禁用拷贝赋值
     *
     * @param[in]   {&} const DsmlToolCallFormatter
     * @return      none
     * @doxygen_sig_fp deb7a8ada6c45c17
     */
    DsmlToolCallFormatter &operator=(const DsmlToolCallFormatter &) = delete;

    /**
     * @brief       喂入一帧工具调用增量，返回还原出的官方 DSML 文本片段
     *
     * @param[in]   {id} const QString& 工具调用 ID
     * @param[in]   {name} const QString& 工具名（可空）
     * @param[in]   {arguments_delta} const QString& 参数增量
     * @return      还原出的文本片段
     * @doxygen_sig_fp 3e4163426639c58d
     */
    QString feed(const QString &id, const QString &name, const QString &arguments_delta);

    /**
     * @brief       全部已开始工具调用均闭合时返回容器闭标签，否则返回空串
     *
     * @return      容器闭标签或空串
     * @doxygen_sig_fp 48a69f707ceda446
     */
    QString close_container();

    /**
     * @brief       重置还原器，清空全部工具调用状态
     *
     * @return      none
     * @doxygen_sig_fp 191168c58a50a16e
     */
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
