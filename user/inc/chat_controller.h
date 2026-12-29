/**
 * @file        chat_controller.h
 * @brief       聊天控制层接口声明：请求编排、流式合并、停止与重试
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

#include "app_settings.h"
#include "attachment_manager.h"
#include "llm/deepseek_adapter.h"
#include "session_store.h"
#include "token_stats_tracker.h"

#include <QHash>
#include <QMap>
#include <QObject>
#include <QPair>
#include <QStringList>
#include <QTimer>

/// 控制层：组装请求、发起流式请求、合并增量、停止生成、错误处理与重试
class ChatController : public QObject {
    Q_OBJECT
public:
    /**
     * @brief       构造聊天控制层并绑定依赖对象
     *
     */
    ChatController(AppSettings *settings, SessionStore *store, AttachmentManager *attachments,
                   QObject *parent = nullptr);
    /**
     * @brief       析构 ChatController 对象
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp d54c5ec8cccadd23
     */
    ~ChatController() override;

    /**
     * @brief       获取设置对象
     *
     * @return      设置对象指针
     * @doxygen_sig_fp c3166d5bee762eaa
     */
    AppSettings *settings() const { return m_settings; }
    /**
     * @brief       获取附件管理器
     *
     * @return      附件管理器指针
     * @doxygen_sig_fp b4e8c2edd96c76f3
     */
    AttachmentManager *attachments() const { return m_attachments; }
    /**
     * @brief       获取会话存储对象
     *
     * @return      会话存储对象指针
     * @doxygen_sig_fp 2c5c0146f828aa96
     */
    SessionStore *store() const { return m_store; }
    /**
     * @brief       获取当前会话的实时 Token 统计快照
     *
     * @return      实时统计快照
     * @doxygen_sig_fp 00fe033ceed8257c
     */
    LiveTokenStatsSnapshot token_stats_snapshot();

    /**
     * @brief       获取当前会话
     *
     * @return      当前会话引用
     * @doxygen_sig_fp 2a039b36c125ffbb
     */
    const Session &current_session() const { return m_session; }
    /**
     * @brief       获取当前会话 ID
     *
     * @return      当前会话 ID
     * @doxygen_sig_fp f6506e6e340f3e99
     */
    QString current_session_id() const { return m_session.id; }
    /**
     * @brief       判断当前是否正在流式生成
     *
     * @return      是否正在流式生成
     * @doxygen_sig_fp 3461310112147ee8
     */
    bool is_streaming() const { return m_streaming; }

    /**
     * @brief       加载初始会话并刷新界面
     *
     * @return      none
     * @doxygen_sig_fp 349680c49c8c36c9
     */
    void load_initial();
    /**
     * @brief       新建空白会话
     *
     * @return      none
     * @doxygen_sig_fp 23a1cb3815ff45a3
     */
    void new_session();
    /**
     * @brief       切换到指定会话
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 20773b6177177c55
     */
    void switch_session(const QString &id);
    /**
     * @brief       批量删除会话及本地文件
     *
     * @param[in]   {ids} const QStringList& 待删除的会话 ID 列表
     * @return      none
     * @doxygen_sig_fp c9496ba6bc1b4c69
     */
    void delete_sessions(const QStringList &ids);
    /**
     * @brief       重命名会话并保存
     *
     * @param[in]   {id} const QString& 对象标识
     * @param[in]   {title} const QString& 会话标题
     * @return      none
     * @doxygen_sig_fp 1e6b81f3ec06f461
     */
    void rename_session(const QString &id, const QString &title);
    /**
     * @brief       设置会话置顶状态并保存（不改变更新时间）
     *
     * @param[in]   {id} const QString& 对象标识
     * @param[in]   {pinned} bool 是否置顶
     * @return      none
     * @doxygen_sig_fp 1544389d2d92ddb8
     */
    void set_session_pinned(const QString &id, bool pinned);

    /**
     * @brief       发送用户消息并开始新一轮回复
     *
     * 非 DeepSeek 协议仅允许图片附件（以 base64 内容块内联发送），文档附件需 DeepSeek 账号协议。
     *
     * @param[in]   {text} const QString& 文本内容
     * @param[in]   {attachments} const QVector<llm::MessageAttachment>& 附件列表
     * @param[in]   {thinking} bool 是否开启深度思考
     * @param[in]   {search} bool 是否开启联网搜索
     * @return      none
     * @doxygen_sig_fp 81248e3d6251db21
     */
    void send_message(const QString &text, const QVector<llm::MessageAttachment> &attachments,
                      bool thinking, bool search);
    /**
     * @brief       停止当前生成并保存已生成内容
     *
     * @return      none
     * @doxygen_sig_fp 3b24e23464d92f55
     */
    void stop_generation();
    /**
     * @brief       重试上一条失败消息
     *
     * @return      none
     * @doxygen_sig_fp 3095a80faf0329c1
     */
    void retry_last_message();
    /**
     * @brief       使用最新开关重新发送上一条提问
     *
     * @param[in]   {thinking} bool 是否开启深度思考
     * @param[in]   {search} bool 是否开启联网搜索
     * @return      none
     * @doxygen_sig_fp ebbec603620ffad8
     */
    void resend_last_user(bool thinking, bool search);
    /**
     * @brief       按消息下标重试指定轮次（仅允许最后一轮，避免覆盖后续对话）
     *
     * @param[in]   {message_index} int 助手或用户消息下标
     * @return      none
     * @doxygen_sig_fp ea183dc69364a3b1
     */
    void retry_message(int message_index);

signals:
    /**
     * @brief       信号：会话列表发生变化
     *
     * @return      none
     * @doxygen_sig_fp 041998c5e25cbda1
     */
    void sessions_changed();
    /**
     * @brief       信号：会话切换完成
     *
     * @param[in]   {id} const QString& 切换到的会话 ID
     * @return      none
     * @doxygen_sig_fp 1cb90b1fa156d228
     */
    void session_switched(const QString &id);
    /**
     * @brief       信号：会话内容已更新
     *
     * @return      none
     * @doxygen_sig_fp 762488ac63c0cb68
     */
    void session_updated();
    /**
     * @brief       信号：新增一条消息
     *
     * @param[in]   {index} int 新增消息下标
     * @return      none
     * @doxygen_sig_fp a7b638247c6d26c3
     */
    void message_added(int index);
    /**
     * @brief       信号：消息已更新
     *
     * @param[in]   {index} int 更新消息下标
     * @return      none
     * @doxygen_sig_fp be8dfd6946b2f158
     */
    void message_updated(int index);
    /**
     * @brief       信号：流式状态发生变化
     *
     * @param[in]   {streaming} bool 是否正在流式生成
     * @return      none
     * @doxygen_sig_fp c4fd1cd1a4c2456c
     */
    void streaming_changed(bool streaming);
    /**
     * @brief       信号：会话标题已生成
     *
     * @param[in]   {title} const QString& 生成的会话标题
     * @return      none
     * @doxygen_sig_fp c682ddc5b9c3059e
     */
    void title_generated(const QString &title);
    /**
     * @brief       信号：显示状态消息
     *
     * @param[in]   {text} const QString& 状态提示文本
     * @return      none
     * @doxygen_sig_fp abafa0d4acddc440
     */
    void status_message(const QString &text);
    /**
     * @brief       信号：显示错误状态
     *
     * @param[in]   {text} const QString& 错误提示文本
     * @return      none
     * @doxygen_sig_fp 3e64e797561390ca
     */
    void error_status(const QString &text);
    /**
     * @brief       信号：输入框下方统计快照已更新（会话统计 / Token 用量 / 实时 Token 统计）
     *
     * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 实时统计快照
     * @return      none
     * @doxygen_sig_fp 92ee24500c8974b0
     */
    void token_stats_updated(const LiveTokenStatsSnapshot &snapshot);

private slots:
    /**
     * @brief       将流式块合并到当前回复
     *
     * @param[in]   {chunk} const llm::StreamChunk& 流式数据块
     * @return      none
     * @doxygen_sig_fp 411e4d17ee63581c
     */
    void on_chunk(const llm::StreamChunk &chunk);
    /**
     * @brief       处理流式请求完成结果
     *
     * @param[in]   {blocks} const QVector<llm::MessageBlock>& 消息内容块列表
     * @param[in]   {stopReason} const QString& 结束原因
     * @param[in]   {usage} const llm::Usage& Token 用量
     * @param[in]   {title} const QString& 会话标题
     * @return      none
     * @doxygen_sig_fp 93a234293a24e54e
     */
    void on_finished(const QVector<llm::MessageBlock> &blocks, const QString &stopReason,
                     const llm::Usage &usage, const QString &title);
    /**
     * @brief       处理请求失败并决定是否重试
     *
     * @param[in]   {error} const llm::LlmError& 统一错误对象
     * @param[in]   {hadOutput} bool 是否已输出内容
     * @return      none
     * @doxygen_sig_fp e6b190a884e5dba6
     */
    void on_failed(const llm::LlmError &error, bool hadOutput);
    /**
     * @brief       通知界面已安排自动重试
     *
     * @param[in]   {attempt} int 当前重试次数
     * @param[in]   {delayMs} int 延迟毫秒数
     * @return      none
     * @doxygen_sig_fp 2f79addd3a34559e
     */
    void on_retry_scheduled(int attempt, int delayMs);
    /**
     * @brief       轮次重试延迟结束时继续
     *
     * @return      none
     * @doxygen_sig_fp ccb78ddac56b65a4
     */
    void on_round_delay_timeout();

private:
    /**
     * @brief       开始指定轮次的请求流程
     *
     * @param[in]   {user_index} int 用户消息索引
     * @param[in]   {allow_delay} bool 是否允许延迟
     * @return      none
     * @doxygen_sig_fp 35c285e6ef176bdb
     */
    void start_round(int user_index, bool allow_delay);
    /**
     * @brief       为指定轮次构建并发送请求
     *
     * @param[in]   {user_index} int 用户消息索引
     * @return      none
     * @doxygen_sig_fp 5a0e959e2ba66008
     */
    void begin_request_for_round(int user_index);
    /**
     * @brief       附件上传完成后继续发起请求
     *
     * @param[in]   {user_index} int 用户消息索引
     * @return      none
     * @doxygen_sig_fp 12c037e7f70d355a
     */
    void after_uploads_ready(int user_index);
    /**
     * @brief       处理单个附件上传结果并写回所属消息
     *
     * @param[in]   {session_id} const QString& 发起上传时的会话 ID
     * @param[in]   {msg_index} int 附件所属消息下标
     * @param[in]   {message_id} const QString& 附件所属消息 ID
     * @param[in]   {attachment_id} const QString& 附件 ID
     * @param[in]   {ok} bool 是否上传成功
     * @param[in]   {updated} const llm::MessageAttachment& 更新后的附件
     * @param[in]   {error} const QString& 错误信息
     * @return      none
     * @doxygen_sig_fp 6f1c3363e3c655bb
     */
    void on_upload_phase_done(const QString &session_id, int msg_index, const QString &message_id,
                              const QString &attachment_id, bool ok,
                              const llm::MessageAttachment &updated, const QString &error);
    /**
     * @brief       无适配器时直接标记该轮失败
     *
     * @param[in]   {message} const QString& 提示文本
     * @param[in]   {code} const QString& 错误码或错误说明
     * @return      none
     * @doxygen_sig_fp c2f4756d142f28c6
     */
    void fail_round_without_adapter(const QString &message, const QString &code);
    /**
     * @brief       收尾已停止的回复
     *
     * @return      none
     * @doxygen_sig_fp 9e73cd929727a6a2
     */
    void finalize_stopped();
    /**
     * @brief       收尾失败回复并展示错误
     *
     * @param[in]   {error} const llm::LlmError& 统一错误对象
     * @return      none
     * @doxygen_sig_fp 726f259940705fa8
     */
    void finalize_error(const llm::LlmError &error);
    /**
     * @brief       处理 file_id 失效后的补传重试
     *
     * @param[in]   {error} const llm::LlmError& 统一错误对象
     * @return      none
     * @doxygen_sig_fp 6e18d6dd925c2a51
     */
    void handle_file_retry(const llm::LlmError &error);
    /**
     * @brief       切换流式生成状态并通知界面
     *
     * @param[in]   {streaming} bool 是否正在流式生成
     * @return      none
     * @doxygen_sig_fp 3a3a388dca1702d0
     */
    void set_streaming(bool streaming);
    /**
     * @brief       保存当前会话（可选更新摘要时间）
     *
     * @param[in]   {touch} bool 是否更新时间戳
     * @return      none
     * @doxygen_sig_fp 4fac0c535781e546
     */
    void save_current(bool touch = true);
    /**
     * @brief       更新助手消息对应的界面控件
     *
     * @param[in]   {index} int 索引
     * @return      none
     * @doxygen_sig_fp 810ba8ce3992fcd0
     */
    void update_assistant(int index);
    /**
     * @brief       查找流式索引对应的内容块位置
     *
     * @param[in]   {stream_index} int 流式索引
     * @return      整数结果
     * @doxygen_sig_fp 9dcdb1d1f24e2465
     */
    int find_block_position(int stream_index) const;
    /**
     * @brief       检查当前选中的提供商是否存在且可发送（协议、API Key、根地址与模型）
     *
     * @return      判断结果
     * @doxygen_sig_fp fe68ec6e10586b77
     */
    bool check_provider_ready();
    /**
     * @brief       当前选中的提供商是否为 DeepSeek 账号（按 ID 或协议判断，文件上传与联网工具仅支持该协议）
     *
     * @return      判断结果
     * @doxygen_sig_fp 384b47b6f3aa527c
     */
    bool is_deepseek_selected() const;
    /**
     * @brief       刷新当前会话摘要元数据
     *
     * @return      none
     * @doxygen_sig_fp 5cd6a3f273df5a6b
     */
    void refresh_session_meta();
    /**
     * @brief       解析重试入口的消息下标为对应的用户消息下标（不合法返回 -1）
     *
     * @param[in]   {message_index} int 传入的消息下标
     * @return      用户消息下标，不合法返回 -1
     * @doxygen_sig_fp 0f5ef5af719d41fd
     */
    int resolve_retry_user_index(int message_index) const;
    /**
     * @brief       判断指定用户消息是否属于当前最后一轮
     *
     * @param[in]   {user_index} int 用户消息下标
     * @return      属于最后一轮返回 true
     * @doxygen_sig_fp e5d39ce8413064b7
     */
    bool check_last_round(int user_index) const;
    /**
     * @brief       重置指定轮次助手占位并重新发起请求
     *
     * @param[in]   {user_index} int 用户消息下标
     * @param[in]   {thinking} bool 是否开启深度思考
     * @param[in]   {search} bool 是否开启联网搜索
     * @return      none
     * @doxygen_sig_fp d13cfeb5f0977c64
     */
    void resend_user_round(int user_index, bool thinking, bool search);
    /**
     * @brief       安全清理已删除会话的本地附件文件与服务端文件
     *
     * @param[in]   {session} const Session& 待删除的会话
     * @return      none
     * @doxygen_sig_fp 83721c48fb8e5b7d
     */
    void cleanup_session_attachments(const Session &session);
    /**
     * @brief       发出一次当前实时 Token 统计快照
     *
     * @return      none
     * @doxygen_sig_fp c3eed906d3f18e53
     */
    void emit_token_stats();
    /**
     * @brief       结束当前步骤的实时 Token 统计并冻结结算
     *
     * @return      none
     * @doxygen_sig_fp b4dda426e325d621
     */
    void finish_token_stats_step();
    /**
     * @brief       切换会话时恢复该会话上次结算的 Token 统计
     *
     * @return      none
     * @doxygen_sig_fp da7aae2ec983acf0
     */
    void sync_session_token_stats();
    /**
     * @brief       把当前会话的全会话统计与 token 用量填入快照
     *
     * @param[in,out] {snap} LiveTokenStatsSnapshot* 快照
     * @return      none
     * @doxygen_sig_fp 4f5c358ab3d748f4
     */
    void fill_session_totals(LiveTokenStatsSnapshot *snap) const;

    AppSettings *m_settings = nullptr;
    SessionStore *m_store = nullptr;
    AttachmentManager *m_attachments = nullptr;
    DeepSeekAdapter *m_adapter = nullptr;

    Session m_session;
    bool m_streaming = false;
    bool m_cancel_requested = false;
    int m_current_user_index = -1;
    int m_current_assistant_index = -1;
    int m_round_delay_ms = 0;
    int m_file_retry_count = 0;
    bool m_round_thinking = true;
    bool m_round_search = false;
    bool m_waiting_uploads = false;
    int m_upload_remaining = 0;
    bool m_upload_failed = false;
    QString m_upload_error;
    int m_upload_user_index = -1;
    QMap<int, int> m_block_positions; // 翻译器块 index -> 消息 blocks 下标
    QTimer m_round_timer;
    TokenStatsTracker m_token_stats;
    QTimer m_token_stats_timer;
    QHash<QString, TokenStatsSettled> m_session_token_settled; // 各会话上次结算统计
    QHash<int, QPair<QString, QString>> m_stream_tool_info;    // 流式块 index -> {工具调用 ID, 名称}
    QHash<QString, qint64> m_tool_start_ms;                    // 服务端工具调用 ID -> 开始墙钟毫秒
    qint64 m_step_tool_ms = 0;                                 // 当前步骤工具调用累计耗时
};