/**
 * @file        llm_types.h
 * @brief       LLM 消息、内容块、引用与用量等通用数据类型定义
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

#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <QVector>

namespace llm {

/// 文本引用（web_search_result_location）
struct Citation {
    QString type;
    QString url;
    QString title;
    QString citedText;
    QString siteName;
    QString snippet;
    QString pageAge;
};

/// 搜索结果条目
struct SearchResult {
    QString type;
    QString title;
    QString url;
    QString snippet;
    QString siteName;
    QString siteIcon;
    QString pageAge;
};

/// 来源（搜索结果 / 引用 / 链接读取）统一展示结构
struct SourceItem {
    QString title;
    QString url;
    QString snippet;
    QString siteName;
    QString pageAge;
};

/// 链接读取结果正文信息
struct FetchContent {
    QString url;
    QString title;
    QString text;
    QString publishedAt;
    QString mediaType;
};

/// 助手消息内容块（文本 / 思考 / 服务端工具调用 / 工具结果）
struct MessageBlock {
    // text / thinking / server_tool_use / web_search_tool_result / web_fetch_tool_result
    QString type;
    QString text;
    QString signature;
    QVector<Citation> citations;

    // server_tool_use
    QString id;
    QString name;
    QJsonObject input;
    QString kind;

    // tool result
    QString toolUseId;
    bool isError = false;
    QString errorCode;
    QString errorMessage;
    QVector<SearchResult> results;
    FetchContent fetch;
    QString resultSignature;

    // 服务端原始块，用于回放（保留 signature 等字段）
    QJsonObject raw;
};

/// token 用量
struct Usage {
    qint64 inputTokens = 0;
    qint64 outputTokens = 0;
    qint64 cacheReadTokens = 0;
    qint64 cacheCreationTokens = 0;
    QJsonObject raw;
};

/// 附件元信息（用户消息与上传队列共用）
struct MessageAttachment {
    QString id;
    QString name;
    qint64 size = 0;
    QString mime;
    bool isImage = false;
    QString serverId;
    QString localPath;

    // 瞬态上传状态：pending / uploading / uploaded / failed
    QString uploadState;
    QString uploadError;
};

/// 会话消息
struct Message {
    QString id;
    // user / assistant
    QString role;
    QString text;                              // 用户消息文本
    QVector<MessageAttachment> attachments;    // 用户消息附件
    QVector<MessageBlock> blocks;              // 助手消息块
    // done / stopped / refusal / error / streaming
    QString status;
    QString stopReason;
    QString errorCode;
    QString errorMessage;
    bool errorRetryable = false;
    Usage usage;
    QString createdAt;
    QString latestReminder;                    ///< 本轮回复生成时的 latest_reminder 快照（用于跨轮去重与跨天日期还原）
    // 会话统计计时的持久化字段（旧会话缺省为 0 / -1）
    qint64 llmMs = 0;                          ///< 模型墙钟耗时（请求发出到结束）
    qint64 toolMs = 0;                         ///< 工具调用耗时之和
    qint64 firstTokenDelayMs = -1;             ///< 首 token 延迟，-1 表示未记录
    qint64 decodeMs = 0;                       ///< 首 token 到结束的解码耗时
    qint64 decodeTokens = 0;                   ///< 解码耗时对应的官方输出 token
};

enum class StreamChunkType {
    MessageStart,
    BlockStart,
    TextDelta,
    ThinkingDelta,
    SignatureDelta,
    CitationDelta,
    InputJsonDelta,
    BlockStop,
    Title,
    StopReason,
    Usage,
    MessageStop
};

/// 翻译器输出的统一流式块
struct StreamChunk {
    StreamChunkType type = StreamChunkType::MessageStart;
    int index = -1;
    QString text;
    QString signature;
    Citation citation;
    QString partialJson;
    MessageBlock block;
    QString title;
    QString stopReason;
    Usage usage;
};

/**
 * @brief       注册供跨线程队列连接使用的元类型
 *
 * @return      none
 * @doxygen_sig_fp ec2f1ba4e3dc8ff8
 */
void register_meta_types();

} // namespace llm

Q_DECLARE_METATYPE(llm::MessageBlock)
Q_DECLARE_METATYPE(llm::MessageAttachment)
Q_DECLARE_METATYPE(llm::Usage)
Q_DECLARE_METATYPE(llm::StreamChunk)
