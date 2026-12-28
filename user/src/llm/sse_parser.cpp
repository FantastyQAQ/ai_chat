/**
 * @file        sse_parser.cpp
 * @brief       增量 SSE 解析器实现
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
#include "llm/sse_parser.h"

/**
 * @brief       构造 SSE 解析器
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 47871cf55dffb1c4
 */
SseParser::SseParser() = default;

/**
 * @brief       喂入字节并返回可派发的 SSE 事件
 *
 * @param[in]   {bytes} const QByteArray& 字节数据
 * @return      SSE 事件列表
 * @doxygen_sig_fp 7b692a5e6c127988
 */
QVector<SseParser::Event> SseParser::feed(const QByteArray &bytes)
{
    QVector<Event> events;
    m_buffer.append(bytes);

    int pos = 0;
    const int n = m_buffer.size();
    while (pos < n) {
        int i = pos;
        int term_len = 0;
        int term_pos = -1;
        while (i < n) {
            const char c = m_buffer.at(i);
            if (c == '\n') {
                term_pos = i;
                term_len = 1;
                break;
            }
            if (c == '\r') {
                if (i + 1 >= n) {
                    // 末尾的单独 \r：可能是被拆分的 \r\n，等下一段数据再判断
                    term_pos = -1;
                    break;
                }
                term_pos = i;
                term_len = (m_buffer.at(i + 1) == '\n') ? 2 : 1;
                break;
            }
            ++i;
        }
        if (term_pos < 0)
            break;

        const QByteArray line = m_buffer.mid(pos, term_pos - pos);
        pos = term_pos + term_len;
        process_line(line);

        // 空行派发帧；将事件直接收集到 events 中
        if (line.isEmpty()) {
            if (m_has_data) {
                Event ev;
                ev.type = m_event_type.isEmpty() ? QStringLiteral("message") : m_event_type;
                ev.data = m_data_lines.join(QLatin1Char('\n'));
                events.append(ev);
            }
            m_event_type.clear();
            m_data_lines.clear();
            m_has_data = false;
        }
    }

    if (pos > 0)
        m_buffer.remove(0, pos);
    return events;
}

/**
 * @brief       结束输入并处理末尾单独的 \r
 *
 * 规范上未以空行结束的帧在流结束时丢弃；但若剩余缓冲仅为一个 \r，
 * 它本身就是结束当前帧的空行终止符（前半行 \n 已在上一次 feed 消费），需要补派发。
 *
 * @return      流结束时补充派发的事件列表
 * @doxygen_sig_fp 02417ae6f6e2ca30
 */
QVector<SseParser::Event> SseParser::finish()
{
    QVector<Event> events;
    // 仅末尾单独 \r 代表空行；其余残留内容（如 data: incomplete\r）均非完整空行帧，直接丢弃
    if (m_buffer == QByteArrayLiteral("\r") && m_has_data) {
        Event ev;
        ev.type = m_event_type.isEmpty() ? QStringLiteral("message") : m_event_type;
        ev.data = m_data_lines.join(QLatin1Char('\n'));
        events.append(ev);
    }
    m_buffer.clear();
    m_event_type.clear();
    m_data_lines.clear();
    m_has_data = false;
    return events;
}

/**
 * @brief       重置 SSE 解析状态
 *
 * @return      none
 * @doxygen_sig_fp 725c03656c4c85ac
 */
void SseParser::reset()
{
    finish();
}

/**
 * @brief       判断解析器中是否还有未完成帧
 *
 * @return      判断结果
 * @doxygen_sig_fp c345457a91243861
 */
bool SseParser::has_pending() const
{
    return !m_buffer.isEmpty() || m_has_data || !m_event_type.isEmpty();
}

/**
 * @brief       处理 SSE 单行内容
 *
 * @param[in]   {raw_line} const QByteArray& 原始行字节
 * @return      none
 * @doxygen_sig_fp c41a3fc103613991
 */
void SseParser::process_line(const QByteArray &raw_line)
{
    if (raw_line.isEmpty())
        return;

    if (raw_line.startsWith(':'))
        return; // 注释行

    const int colon = raw_line.indexOf(':');
    QByteArray field;
    QByteArray value;
    if (colon < 0) {
        field = raw_line;
    } else {
        field = raw_line.left(colon);
        value = raw_line.mid(colon + 1);
        if (value.startsWith(' '))
            value.remove(0, 1);
    }

    if (field == "event") {
        m_event_type = QString::fromUtf8(value);
    } else if (field == "data") {
        m_data_lines.append(QString::fromUtf8(value));
        m_has_data = true;
    }
    // id、retry 及未知字段忽略
}

/**
 * @brief       派发当前累积的 SSE 事件
 *
 * @return      none
 * @doxygen_sig_fp a38a1d7f286c544d
 */
void SseParser::dispatch()
{
}
