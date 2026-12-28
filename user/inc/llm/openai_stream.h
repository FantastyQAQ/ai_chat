/**
 * @file        openai_stream.h
 * @brief       OpenAI Chat Completions 流式帧转换接口：把 choices[].delta 转换为 Messages 风格事件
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

#include "llm/sse_parser.h"

#include <QString>
#include <QVector>

/// 将 OpenAI Chat Completions 流转换为 DeepSeekTranslator 可识别的 Messages 事件，复用同一套翻译与统计逻辑
class OpenAiStreamConverter {
public:
    /**
     * @brief       转换一条 SSE 事件
     *
     * @param[in]   {event} const SseParser::Event& 原始 SSE 事件
     * @return      需要依次交给翻译器的事件列表
     * @doxygen_sig_fp 589a3f86ffc7e3f6
     */
    QVector<SseParser::Event> convert(const SseParser::Event &event);

    /**
     * @brief       重置转换状态，开始新的一次请求
     *
     * @return      none
     * @doxygen_sig_fp 191168c58a50a16e
     */
    void reset();

    /**
     * @brief       流 EOF 兜底补发结束事件
     *
     * @return      兜底产生的 Messages 风格事件列表
     * @doxygen_sig_fp 7cc641598f55b85c
     */
    QVector<SseParser::Event> finish();

private:
    /**
     * @brief       关闭当前打开的内容块
     *
     * @param[out]  {out} QVector<SseParser::Event>* 事件输出
     * @return      none
     * @doxygen_sig_fp 8c88ba9a17c79219
     */
    void close_block(QVector<SseParser::Event> *out);

    /**
     * @brief       打开新的内容块，类型不同时先关闭旧块
     *
     * @param[in]   {kind} const QString& 块类型：text 或 thinking
     * @param[out]  {out} QVector<SseParser::Event>* 事件输出
     * @return      none
     * @doxygen_sig_fp 63c170d50e9b5b28
     */
    void open_block(const QString &kind, QVector<SseParser::Event> *out);

    bool m_started = false;
    bool m_stopped = false;
    bool m_stop_sent = false;
    int m_next_index = 0;
    int m_open_index = -1;
    QString m_open_kind;
};
