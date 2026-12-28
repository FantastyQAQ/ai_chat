/**
 * @file        deepseek_adapter.h
 * @brief       DeepSeek / Anthropic / OpenAI 兼容适配器接口声明（请求组装、图片内联、SSE 解析与重试）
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

#include "llm/deepseek_translator.h"
#include "llm/llm_adapter.h"
#include "llm/openai_stream.h"
#include "llm/retry_policy.h"
#include "llm/sse_parser.h"

#include <QDate>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>

class DeepSeekAdapter : public LlmAdapter {
    Q_OBJECT
public:
    /**
     * @brief       构造 DeepSeek 适配器并初始化网络与定时器
     *
     */
    explicit DeepSeekAdapter(QObject *parent = nullptr);
    /**
     * @brief       析构 DeepSeekAdapter 对象
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 43aff7c69fc01ad8
     */
    ~DeepSeekAdapter() override;

    /**
     * @brief       发送聊天请求并开始解析响应
     *
     * @param[in]   {request} const llm::ChatRequest& 请求参数
     * @return      none
     * @doxygen_sig_fp 2ade2f9d2c07cf59
     */
    void send_request(const llm::ChatRequest &request) override;
    /**
     * @brief       中止当前请求
     *
     * @return      none
     * @doxygen_sig_fp 834b8d4c648e00e7
     */
    void abort_request() override;
    /**
     * @brief       判断适配器当前是否在请求中
     *
     * @return      判断结果
     * @doxygen_sig_fp d8a76ab3dde1eba9
     */
    bool is_busy() const override;

    // ---- 纯函数工具，便于单元测试 ----
    /**
     * @brief       规范化 API 根地址（去尾部斜杠）
     *
     * @param[in]   {baseUrl} const QString& API 根地址
     * @return      字符串结果
     * @doxygen_sig_fp 7e4be0ca2b631bbc
     */
    static QString normalize_base_url(const QString &baseUrl);
    /**
     * @brief       返回默认系统提示词
     *
     * @return      字符串结果
     * @doxygen_sig_fp bca7235880d90f08
     */
    static QString default_system_prompt();
    /**
     * @brief       生成 latest_reminder 文本
     *
     * @param[in]   {date} const QDate& 日期
     * @return      字符串结果
     * @doxygen_sig_fp eba035101688f2a9
     */
    static QString latest_reminder_text(const QDate &date = QDate::currentDate());
    /**
     * @brief       判断 DeepSeek 模型是否支持服务端工具、标题与 latest_reminder 扩展
     *
     * @param[in]   {model} const QString& 模型 ID（空串按默认模型处理）
     * @return      支持返回 true，否则 false
     * @doxygen_sig_fp bae58eec4a6f245a
     */
    static bool supports_deepseek_extensions(const QString &model);
    /**
     * @brief       按协议构建请求体 JSON（DeepSeek / anthropic-messages / openai-completions）
     *
     * @param[in]   {request} const llm::ChatRequest& 请求参数
     * @return      JSON 对象
     * @doxygen_sig_fp 344132e05b9bb92b
     */
    static QJsonObject build_request_body(const llm::ChatRequest &request);
    /**
     * @brief       构建 anthropic-messages 协议提供商的请求体（不含 DeepSeek 扩展字段）
     *
     * @param[in]   {request} const llm::ChatRequest& 请求参数
     * @return      JSON 对象
     * @doxygen_sig_fp 775974a1e5cb1503
     */
    static QJsonObject build_messages_body(const llm::ChatRequest &request);
    /**
     * @brief       构建 OpenAI Chat Completions 请求体，系统提示作为首条 system 消息
     *
     * @param[in]   {request} const llm::ChatRequest& 请求参数
     * @return      JSON 对象
     * @doxygen_sig_fp c53c0cfffb99a1d2
     */
    static QJsonObject build_chat_completions_body(const llm::ChatRequest &request);
    /**
     * @brief       构建不含 DeepSeek 扩展的消息数组，用于 anthropic-messages 与 openai-completions 协议（图片附件以 base64 内容块内联）
     *
     * @param[in]   {history} const QVector<llm::Message>& 历史消息
     * @param[in]   {current} const llm::Message& 本轮用户消息
     * @param[in]   {protocol_name} const QString& 接入协议，决定图片内容块格式
     * @return      消息数组
     * @doxygen_sig_fp e981213d280d0152
     */
    static QJsonArray build_plain_messages(const QVector<llm::Message> &history, const llm::Message &current,
                                           const QString &protocol_name = QString());
    /**
     * @brief       构建不支持 DeepSeek 扩展的模型（如 deepseek-v4-pro）的消息数组：保留 document 文件块，不回传图片、工具与思考
     *
     * @param[in]   {history} const QVector<llm::Message>& 历史消息
     * @param[in]   {current} const llm::Message& 本轮用户消息
     * @return      消息数组
     * @doxygen_sig_fp 203982718461cf63
     */
    static QJsonArray build_basic_messages(const QVector<llm::Message> &history, const llm::Message &current);
    /**
     * @brief       构建请求 messages 数组
     *
     * @param[in]   {history} const QVector<llm::Message>& 历史消息列表
     * @param[in]   {current} const llm::Message& 当前消息或列表项
     * @param[in]   {date} const QDate& 日期
     * @return      JSON 数组
     * @doxygen_sig_fp da6d1cde32b16b70
     */
    static QJsonArray build_messages(const QVector<llm::Message> &history, const llm::Message &current,
                                     const QDate &date = QDate::currentDate());
    /**
     * @brief       构建用户消息 JSON
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @param[in]   {reminder} const QString& latest_reminder 文本
     * @return      JSON 对象
     * @doxygen_sig_fp 16b9ba6835a112d8
     */
    static QJsonObject build_user_message(const llm::Message &message, const QString &reminder);
    /**
     * @brief       构建历史助手消息内容块
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      JSON 数组
     * @doxygen_sig_fp 7368a4ef3a098c4f
     */
    static QJsonArray build_assistant_content(const llm::Message &message);
    /**
     * @brief       判断消息数组是否包含文件块
     *
     * @param[in]   {messages} const QJsonArray& 消息数组
     * @return      判断结果
     * @doxygen_sig_fp a520328e85bdccc4
     */
    static bool has_file_blocks(const QJsonArray &messages);
    /**
     * @brief       判断助手消息是否可用于上下文回放
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      操作是否成功
     * @doxygen_sig_fp 545393a1af9a1491
     */
    static bool assistant_message_usable(const llm::Message &message);
    /**
     * @brief       构造带鉴权与版本头的网络请求
     *
     * @param[in]   {url} const QString& 请求地址
     * @param[in]   {apiKey} const QString& API Key
     * @param[in]   {beta} bool 是否附加 files beta 头
     * @param[in]   {eventStream} bool 是否期望 SSE 流
     * @return      构造好的网络请求
     * @doxygen_sig_fp 1bb3df0f4665ff8b
     */
    static QNetworkRequest make_api_request(const QString &url, const QString &apiKey, bool beta,
                                            bool eventStream);
    /**
     * @brief       为 commandcode.ai 网关附加 CommandCode-Session-Id 头（其他主机不发送）
     *
     * @param[in,out] {req} QNetworkRequest* 待补充头的网络请求
     * @param[in]   {request} const llm::ChatRequest& 请求参数，使用其中的 baseUrl 与 sessionId
     * @return      none
     * @doxygen_sig_fp 1fd13fe2818f635d
     */
    static void apply_gateway_headers(QNetworkRequest *req, const llm::ChatRequest &request);

    RetryPolicy retry_policy;

signals:
    /**
     * @brief       信号：忙碌状态发生变化
     *
     * @param[in]   {busy} bool 是否处于请求中
     * @return      none
     * @doxygen_sig_fp 10ac6e28ecebba9a
     */
    void busy_changed(bool busy);

private slots:
    /**
     * @brief       读取网络回复中的数据并喂给 SSE 解析器
     *
     * @return      none
     * @doxygen_sig_fp 3149a26780b0f854
     */
    void on_ready_read();
    /**
     * @brief       处理网络回复结束事件
     *
     * @return      none
     * @doxygen_sig_fp 2f04dcb3cced4590
     */
    void on_finished();
    /**
     * @brief       处理流式空闲超时
     *
     * @return      none
     * @doxygen_sig_fp aed2bdd39feb8ba3
     */
    void on_idle_timeout();
    /**
     * @brief       到达重试时间后重新发起请求
     *
     * @return      none
     * @doxygen_sig_fp 4206bfa1d501b48e
     */
    void on_retry_timeout();

private:
    enum class AbortReason { None, User, Timeout };

    /**
     * @brief       发起一次请求尝试
     *
     * @return      none
     * @doxygen_sig_fp 3dd27a1dd90837ea
     */
    void start_attempt();
    /**
     * @brief       解析一段 SSE 字节数据
     *
     * @param[in]   {data} const QByteArray& 数据内容
     * @return      none
     * @doxygen_sig_fp 4bea1e05b900e070
     */
    void process_sse_bytes(const QByteArray &data);
    /**
     * @brief       正常 EOF 时补派发残留 SSE 事件并兜底结束 OpenAI 流
     *
     * @return      none
     * @doxygen_sig_fp 498dfc2f7e1420b9
     */
    void flush_eof_events();
    /**
     * @brief       资源释放后按中止原因、状态码与翻译结果发出终态信号
     *
     * @param[in]   {abort_reason} AbortReason 中止原因
     * @param[in]   {status} int HTTP 状态码
     * @param[in]   {nerr} QNetworkReply::NetworkError 网络错误码
     * @param[in]   {net_error_text} const QString& 网络错误文本
     * @param[in]   {req_id} const QString& 请求 ID
     * @return      none
     * @doxygen_sig_fp 428f2010adc5dc1e
     */
    void handle_eof_result(AbortReason abort_reason, int status, QNetworkReply::NetworkError nerr,
                           const QString &net_error_text, const QString &req_id);
    /**
     * @brief       转换并分发一批原始 SSE 事件
     *
     * @param[in]   {events} const QVector<SseParser::Event>& 原始 SSE 事件列表
     * @return      none
     * @doxygen_sig_fp b3aec1ecf908473d
     */
    void process_raw_events(const QVector<SseParser::Event> &events);
    /**
     * @brief       处理一条 SSE 事件并分发外部信号
     *
     * @param[in]   {event} const SseParser::Event& 事件对象
     * @return      none
     * @doxygen_sig_fp 6be454bec46de061
     */
    void handle_event(const SseParser::Event &event);
    /**
     * @brief       收到 message_stop 后幂等成功收尾
     *
     * @return      none
     * @doxygen_sig_fp 098c6b5fece67248
     */
    void finish_success();
    /**
     * @brief       对请求失败进行分类与重试
     *
     * @param[in]   {error} const llm::LlmError& 统一错误对象
     * @param[in]   {allowRetry} bool 是否允许自动重试
     * @return      none
     * @doxygen_sig_fp c11049ae37835021
     */
    void handle_failure(const llm::LlmError &error, bool allowRetry);
    /**
     * @brief       以错误结束当前请求
     *
     * @param[in]   {error} const llm::LlmError& 统一错误对象
     * @return      none
     * @doxygen_sig_fp 999ac888069b19ef
     */
    void finish_with_error(const llm::LlmError &error);
    /**
     * @brief       清空当前回复的翻译状态
     *
     * @return      none
     * @doxygen_sig_fp 04c1354b55fc38c3
     */
    void reset_reply();
    /**
     * @brief       设置忙碌状态并发出通知
     *
     * @param[in]   {busy} bool 是否忙碌
     * @return      none
     * @doxygen_sig_fp 4b6d5be2704f8fc6
     */
    void set_busy(bool busy);
    /**
     * @brief       返回当前请求 ID
     *
     * @return      字符串结果
     * @doxygen_sig_fp 6b964cdfcc71a088
     */
    QString current_request_id() const;

    QNetworkAccessManager *m_nam = nullptr;
    QPointer<QNetworkReply> m_reply;
    QTimer m_idle_timer;
    QTimer m_retry_timer;

    llm::ChatRequest m_request;
    SseParser m_sse;
    DeepSeekTranslator m_translator;
    OpenAiStreamConverter m_openai;

    bool m_busy = false;
    bool m_got_stop = false;
    bool m_had_output = false;
    bool m_error_handled = false;
    int m_attempt = 0;
    AbortReason m_abort_reason = AbortReason::None;
    QString m_request_id;
    QString m_stop_reason;
    QString m_title;
    llm::Usage m_usage;
    QByteArray m_error_body;  ///< HTTP 错误响应的原始字节（JSON，不经过 SSE 解析）
};