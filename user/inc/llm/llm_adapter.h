/**
 * @file        llm_adapter.h
 * @brief       LLM 适配器抽象接口与 ChatRequest 定义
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

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

namespace llm {

/// 一次对话请求的参数
struct ChatRequest {
    QString protocol; // 接入协议，见 protocol 命名空间；留空按 DeepSeek 处理
    QString sessionId; // 会话标识；部分网关（commandcode.ai）要求每个会话携带稳定的 CommandCode-Session-Id
    QString apiKey;
    QString baseUrl;
    QString model;
    QString system;
    bool thinking = true;
    bool searchEnabled = false;
    bool titleEnabled = false;
    bool hasFileBlocks = false;
    int maxTokens = 0; // 0 表示不发送 max_tokens
    QJsonArray messages; // 已按协议组装好的 messages 数组
};

} // namespace llm

/// LLM 适配器抽象接口
class LlmAdapter : public QObject {
    Q_OBJECT
public:
    /**
     * @brief       构造 LLM 适配器基类
     *
     */
    explicit LlmAdapter(QObject *parent = nullptr);
    /**
     * @brief       析构 LlmAdapter 对象
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 46d770062344d5d9
     */
    ~LlmAdapter() override;

    /**
     * @brief       发送聊天请求并开始解析响应
     *
     * @param[in]   {request} const llm::ChatRequest& 请求参数
     * @return      none
     * @doxygen_sig_fp eb8218af02d561ac
     */
    virtual void send_request(const llm::ChatRequest &request) = 0;
    /**
     * @brief       获取中止请求
     *
     * @return      none
     * @doxygen_sig_fp 96ac5f1f60d3c104
     */
    virtual void abort_request() = 0;
    /**
     * @brief       判断适配器当前是否在请求中
     *
     * @return      是否正在请求中
     * @doxygen_sig_fp a02663d1189860e9
     */
    virtual bool is_busy() const = 0;

signals:
    /**
     * @brief       信号：收到流式块
     *
     * @param[in]   {chunk} const llm::StreamChunk& 流式增量块
     * @return      none
     * @doxygen_sig_fp b42b41cd2d2b76fc
     */
    void chunk_received(const llm::StreamChunk &chunk);
    /**
     * @brief       信号：请求完成
     *
     * @param[in]   {blocks} const QVector<llm::MessageBlock>& 已完成的消息块列表
     * @param[in]   {stopReason} const QString& 结束原因
     * @param[in]   {usage} const llm::Usage& Token 用量
     * @param[in]   {title} const QString& 服务端生成的标题
     * @return      none
     * @doxygen_sig_fp a9fce25e604e3d1c
     */
    void request_finished(const QVector<llm::MessageBlock> &blocks, const QString &stopReason,
                          const llm::Usage &usage, const QString &title);
    /**
     * @brief       信号：请求失败
     *
     * @param[in]   {error} const llm::LlmError& 失败错误对象
     * @param[in]   {hadOutput} bool 失败前是否已有输出
     * @return      none
     * @doxygen_sig_fp 15703a2de417a728
     */
    void request_failed(const llm::LlmError &error, bool hadOutput);
    /**
     * @brief       信号：已安排自动重试
     *
     * @param[in]   {attempt} int 重试次数（从 0 开始）
     * @param[in]   {delayMs} int 等待毫秒数
     * @return      none
     * @doxygen_sig_fp 9d8bd28f008e4a76
     */
    void retry_scheduled(int attempt, int delayMs);
};
