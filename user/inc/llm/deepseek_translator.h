/**
 * @file        deepseek_translator.h
 * @brief       Anthropic SSE 事件到 StreamChunk 的翻译状态机接口声明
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
#include "llm/llm_types.h"

#include <QMap>

/// 把 Anthropic 兼容 SSE 事件翻译为统一 StreamChunk 的纯状态机
class DeepSeekTranslator {
public:
    /**
     * @brief       构造事件翻译器
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 1f4ce4cfaa525e9e
     */
    DeepSeekTranslator();

    /**
     * @brief       解析单条 SSE 事件并生成流式块
     *
     * @param[in]   {event} const QString& 事件对象
     * @param[in]   {data} const QString& 数据内容
     * @param[out]  {ok} bool* 是否成功输出
     * @param[out]  {error} QString* 错误信息输出
     * @return      流式块列表
     * @doxygen_sig_fp c86161761b81435b
     */
    QVector<llm::StreamChunk> process_event(const QString &event, const QString &data,
                                            bool *ok = nullptr, QString *error = nullptr);

    /**
     * @brief       重置事件翻译状态
     *
     * @return      none
     * @doxygen_sig_fp 191168c58a50a16e
     */
    void reset();

    /**
     * @brief       判断流是否已收到 message_stop
     *
     * @return      是否已收到 message_stop
     * @doxygen_sig_fp 7f25829cbeb1f73f
     */
    bool is_finished() const { return m_finished; }
    /**
     * @brief       判断本轮是否被安全拒绝
     *
     * @return      本轮是否被安全拒绝
     * @doxygen_sig_fp 8163c627a5a613be
     */
    bool is_refused() const { return m_refused; }
    /**
     * @brief       返回结束原因
     *
     * @return      服务端返回的结束原因
     * @doxygen_sig_fp 8e7599505abc5d10
     */
    QString stop_reason() const { return m_stopReason; }
    /**
     * @brief       返回服务端生成的会话标题
     *
     * @return      服务端生成的会话标题
     * @doxygen_sig_fp 167dc9d3e26824ee
     */
    QString title() const { return m_title; }
    /**
     * @brief       返回本轮 Token 用量
     *
     * @return      本轮 Token 用量
     * @doxygen_sig_fp 29a5d77ccccb35a8
     */
    llm::Usage usage() const { return m_usage; }

    /**
     * @brief       返回已完成的内容块列表
     *
     * @return      内容块列表
     * @doxygen_sig_fp d4e7eb24ee5bc120
     */
    QVector<llm::MessageBlock> completed_blocks() const;

private:
    /**
     * @brief       解析文本引用对象
     *
     * @param[in]   {obj} const QJsonObject& JSON 对象
     * @return      引用对象
     * @doxygen_sig_fp 29722f23147369d0
     */
    static llm::Citation parse_citation(const QJsonObject &obj);
    /**
     * @brief       解析 content_block_start 内容块
     *
     * @param[in]   {index} int 索引
     * @param[in]   {cb} const QJsonObject& JSON 对象
     * @return      解析出的内容块
     * @doxygen_sig_fp 230409af4b4ae00c
     */
    static llm::MessageBlock parse_block_start(int index, const QJsonObject &cb);
    /**
     * @brief       解析 Token 用量对象
     *
     * @param[in]   {obj} const QJsonObject& JSON 对象
     * @param[in]   {usage} llm::Usage* Token 用量输出
     * @return      none
     * @doxygen_sig_fp 5b392865364ddcfb
     */
    static void parse_usage(const QJsonObject &obj, llm::Usage *usage);
    /**
     * @brief       处理内容块增量事件
     *
     * @param[in]   {index} int 索引
     * @param[in]   {delta} const QJsonObject& 增量对象
     * @param[out]  {out} QVector<llm::StreamChunk>* 输出结果
     * @return      none
     * @doxygen_sig_fp b9796300334489ee
     */
    void handle_block_delta(int index, const QJsonObject &delta, QVector<llm::StreamChunk> *out);
    /**
     * @brief       处理内容块结束事件
     *
     * @param[in]   {index} int 索引
     * @param[out]  {out} QVector<llm::StreamChunk>* 输出结果
     * @return      none
     * @doxygen_sig_fp 91c179278ec2166a
     */
    void handle_block_stop(int index, QVector<llm::StreamChunk> *out);

    QMap<int, llm::MessageBlock> m_blocks;
    QMap<int, QString> m_partial_json;
    QMap<int, bool> m_block_completed;
    QString m_stopReason;
    QString m_title;
    llm::Usage m_usage;
    bool m_finished = false;
    bool m_refused = false;
};
