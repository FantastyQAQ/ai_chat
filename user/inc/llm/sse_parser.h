/**
 * @file        sse_parser.h
 * @brief       增量 SSE 解析器接口声明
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
#include <QString>
#include <QStringList>
#include <QVector>

/// 增量 SSE 解析器（兼容 \r\n、\r、\n，支持多行 data 与注释行）
class SseParser {
public:
    struct Event {
        QString type;
        QString data;
    };

    /**
     * @brief       构造 SSE 解析器
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 15e860d0cf64c503
     */
    SseParser();

    /**
     * @brief       喂入字节并返回可派发的 SSE 事件
     *
     * @param[in]   {bytes} const QByteArray& 字节数据
     * @return      SSE 事件列表
     * @doxygen_sig_fp 2608350141359e11
     */
    QVector<Event> feed(const QByteArray &bytes);

    /**
     * @brief       结束输入，末尾 \r 构成空行时派发最后一帧并丢弃其余未完成帧
     *
     * @return      流结束时补充派发的事件列表
     * @doxygen_sig_fp dde4b0607e74fcda
     */
    QVector<Event> finish();

    /**
     * @brief       重置 SSE 解析状态
     *
     * @return      none
     * @doxygen_sig_fp 191168c58a50a16e
     */
    void reset();

    /**
     * @brief       判断解析器中是否还有未完成帧
     *
     * @return      判断结果
     * @doxygen_sig_fp cb21fab2571714d3
     */
    bool has_pending() const;

private:
    /**
     * @brief       处理 SSE 单行内容
     *
     * @param[in]   {line} const QByteArray& 原始行字节
     * @return      none
     * @doxygen_sig_fp 5e44ad5b0ec34d48
     */
    void process_line(const QByteArray &line);
    /**
     * @brief       派发当前累积的 SSE 事件
     *
     * @return      none
     * @doxygen_sig_fp b4ad8bbc1633e7c3
     */
    void dispatch();

    QByteArray m_buffer;
    QString m_event_type;
    QStringList m_data_lines;
    bool m_has_data = false;
};
