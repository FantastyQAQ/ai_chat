/**
 * @file        chat_controller.cpp
 * @brief       聊天控制层实现：请求组装、流式合并、停止与重试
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
#include "chat_controller.h"

#include "app_info.h"

#include <QDate>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>

namespace {

/**
 * @brief       生成新的消息 ID
 *
 * @return      字符串结果
 * @doxygen_sig_fp 932faa649c175bb5
 */
QString new_message_id()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

/**
 * @brief       修正从磁盘加载的会话状态
 *
 * @param[in]   {session} Session& 会话对象
 * @return      none
 * @doxygen_sig_fp bb31429bd69b28ea
 */
void normalize_loaded_session(Session &session)
{
    for (auto &m : session.messages) {
        if (m.role == QLatin1String("assistant") && m.status == QLatin1String("streaming")) {
            m.status = QStringLiteral("stopped");
            m.stopReason = QStringLiteral("aborted");
        }
        for (auto &a : m.attachments) {
            if (a.uploadState.isEmpty())
                a.uploadState = a.serverId.isEmpty() ? QStringLiteral("pending") : QStringLiteral("uploaded");
        }
    }
}

} // namespace

/**
 * @brief       构造聊天控制器并连接信号
 *
 * @param[in]   {settings} AppSettings* 设置对象
 * @param[in]   {store} SessionStore* 会话存储对象
 * @param[in]   {attachments} AttachmentManager* 附件列表
 * @param[in]   {parent} QObject* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 340c24a725f905c9
 */
ChatController::ChatController(AppSettings *settings, SessionStore *store, AttachmentManager *attachments,
                               QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_store(store)
    , m_attachments(attachments)
{
    m_adapter = new DeepSeekAdapter(this);
    connect(m_adapter, &LlmAdapter::chunk_received, this, &ChatController::on_chunk);
    connect(m_adapter, &LlmAdapter::request_finished, this, &ChatController::on_finished);
    connect(m_adapter, &LlmAdapter::request_failed, this, &ChatController::on_failed);
    connect(m_adapter, &LlmAdapter::retry_scheduled, this, &ChatController::on_retry_scheduled);

    m_round_timer.setSingleShot(true);
    connect(&m_round_timer, &QTimer::timeout, this, &ChatController::on_round_delay_timeout);

    m_round_thinking = m_settings->thinking_default();
    m_round_search = m_settings->search_default();
}

/**
 * @brief       析构 ChatController 对象
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 18d53c37fbdada14
 */
ChatController::~ChatController()
{
    if (m_adapter)
        m_adapter->abort_request();
}

/**
 * @brief       加载初始会话并刷新界面
 *
 * @return      none
 * @doxygen_sig_fp 6b96cc7fc0210fc0
 */
void ChatController::load_initial()
{
    QVector<SessionMeta> metas = m_store->list_sessions();
    QString want = m_settings->last_session_id();
    if (!want.isEmpty()) {
        bool found = false;
        for (const SessionMeta &meta : metas) {
            if (meta.id == want) {
                found = true;
                break;
            }
        }
        if (!found)
            want.clear();
    }
    if (want.isEmpty() && !metas.isEmpty())
        want = metas.first().id;

    if (!want.isEmpty()) {
        Session loaded;
        QString err;
        if (m_store->load_session(want, &loaded, &err)) {
            normalize_loaded_session(loaded);
            m_session = loaded;
            m_settings->set_last_session_id(m_session.id);
            emit sessions_changed();
            emit session_switched(m_session.id);
            emit session_updated();
            return;
        }
    }
    m_session = m_store->create_session();
    m_settings->set_last_session_id(m_session.id);
    emit sessions_changed();
    emit session_switched(m_session.id);
    emit session_updated();
}

/**
 * @brief       新建空白会话
 *
 * @return      none
 * @doxygen_sig_fp a3f7fa9cfb4c0afd
 */
void ChatController::new_session()
{
    if (m_streaming) {
        emit status_message(QStringLiteral("请先停止当前生成"));
        return;
    }
    m_session = m_store->create_session();
    m_settings->set_last_session_id(m_session.id);
    emit session_switched(m_session.id);
    emit session_updated();
    emit sessions_changed();
}

/**
 * @brief       切换到指定会话
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp d10a90fb0fd3ba76
 */
void ChatController::switch_session(const QString &id)
{
    if (m_streaming) {
        emit status_message(QStringLiteral("请先停止当前生成"));
        return;
    }
    if (id == m_session.id)
        return;
    Session loaded;
    QString err;
    if (!m_store->load_session(id, &loaded, &err)) {
        emit error_status(QStringLiteral("无法打开会话：") + err);
        return;
    }
    normalize_loaded_session(loaded);
    m_session = loaded;
    m_settings->set_last_session_id(id);
    emit session_switched(id);
    emit session_updated();
}

/**
 * @brief       批量删除会话及本地文件
 *
 * @param[in]   {ids} const QStringList& 待删除的会话 ID 列表
 * @return      none
 * @doxygen_sig_fp df4bc4c3907010a9
 */
void ChatController::delete_sessions(const QStringList &ids)
{
    if (m_streaming && ids.contains(m_session.id)) {
        emit status_message(QStringLiteral("请先停止当前生成"));
        return;
    }
    for (const QString &id : ids)
        m_store->delete_session(id);
    if (ids.contains(m_session.id)) {
        const QVector<SessionMeta> metas = m_store->list_sessions();
        if (!metas.isEmpty()) {
            Session loaded;
            if (m_store->load_session(metas.first().id, &loaded)) {
                normalize_loaded_session(loaded);
                m_session = loaded;
                m_settings->set_last_session_id(m_session.id);
                emit session_switched(m_session.id);
                emit session_updated();
                emit sessions_changed();
                return;
            }
        }
        m_session = m_store->create_session();
        m_settings->set_last_session_id(m_session.id);
        emit session_switched(m_session.id);
        emit session_updated();
        emit sessions_changed();
        return;
    }
    emit sessions_changed();
}

/**
 * @brief       重命名会话并保存
 *
 * @param[in]   {id} const QString& 对象标识
 * @param[in]   {title} const QString& 会话标题
 * @return      none
 * @doxygen_sig_fp 3cb164039cf194e1
 */
void ChatController::rename_session(const QString &id, const QString &title)
{
    const QString t = title.trimmed();
    if (t.isEmpty())
        return;
    Session target;
    bool is_current = (id == m_session.id);
    if (is_current) {
        m_session.title = t;
        m_session.titleLocked = true;
        m_session.updatedAt = QDateTime::currentDateTime();
        target = m_session;
    } else {
        QString err;
        if (!m_store->load_session(id, &target, &err))
            return;
        target.title = t;
        target.titleLocked = true;
        target.updatedAt = QDateTime::currentDateTime();
    }
    m_store->save_session(target);
    if (is_current) {
        emit title_generated(t);
        emit session_updated();
    }
    emit sessions_changed();
}

/**
 * @brief       设置会话置顶状态并保存（不改变更新时间）
 *
 * @param[in]   {id} const QString& 对象标识
 * @param[in]   {pinned} bool 是否置顶
 * @return      none
 * @doxygen_sig_fp 9314af959372e53c
 */
void ChatController::set_session_pinned(const QString &id, bool pinned)
{
    Session target;
    if (id == m_session.id) {
        m_session.pinned = pinned;
        target = m_session;
    } else {
        QString err;
        if (!m_store->load_session(id, &target, &err))
            return;
        target.pinned = pinned;
    }
    m_store->save_session(target);
    emit sessions_changed();
}

/**
 * @brief       检查当前选中模型的提供商是否可以发送（协议、API Key、根地址与模型）
 *
 * @return      判断结果
 * @doxygen_sig_fp 87b3a5e2769b0f0a
 */
bool ChatController::check_provider_ready()
{
    const ModelProvider p = m_settings->provider(m_settings->selected_provider_id());
    if (!protocol::is_sendable(p.protocol)) {
        emit error_status(QStringLiteral("“%1”使用的协议（%2）暂不支持发送，请在“设置”中选择其他模型。")
                              .arg(p.name, protocol::display_name(p.protocol)));
        return false;
    }
    if (effective_api_key(p).trimmed().isEmpty()) {
        const QString msg = p.envKey.isEmpty()
                                ? QStringLiteral("请先在“设置”中填写 %1 的 API Key。").arg(p.name)
                                : QStringLiteral("请先在“设置”中填写 %1 的 API Key，或设置环境变量 %2。")
                                      .arg(p.name, p.envKey);
        emit error_status(msg);
        return false;
    }
    if (p.baseUrl.trimmed().isEmpty() && !is_deepseek_selected()) {
        emit error_status(QStringLiteral("请先在“设置”中填写 %1 的 API 根地址。").arg(p.name));
        return false;
    }
    if (m_settings->selected_model().trimmed().isEmpty()) {
        emit error_status(QStringLiteral("请先在“设置”中选择模型。"));
        return false;
    }
    return true;
}

/**
 * @brief       当前选中的提供商是否为 DeepSeek 账号（附件上传与联网工具仅支持该协议）
 *
 * @return      判断结果
 * @doxygen_sig_fp 744f3762edcda435
 */
bool ChatController::is_deepseek_selected() const
{
    const QString proto = m_settings->provider(m_settings->selected_provider_id()).protocol;
    return proto.isEmpty() || proto == QLatin1String(protocol::kDeepSeek);
}

/**
 * @brief       发送用户消息并开始新一轮回复
 *
 * @param[in]   {text} const QString& 文本内容
 * @param[in]   {attachments} const QVector<llm::MessageAttachment>& 附件列表
 * @param[in]   {thinking} bool 是否开启深度思考
 * @param[in]   {search} bool 是否开启联网搜索
 * @return      none
 * @doxygen_sig_fp 52a10a42c40a7b81
 */
void ChatController::send_message(const QString &text, const QVector<llm::MessageAttachment> &attachments,
                                  bool thinking, bool search)
{
    if (m_streaming) {
        emit status_message(QStringLiteral("正在生成中，请先停止"));
        return;
    }
    if (text.trimmed().isEmpty() && attachments.isEmpty())
        return;
    if (!check_provider_ready())
        return;
    if (!attachments.isEmpty() && !is_deepseek_selected()) {
        emit error_status(QStringLiteral("当前模型暂不支持附件，请移除附件或切换到 DeepSeek 账号。"));
        return;
    }

    llm::Message user;
    user.id = new_message_id();
    user.role = QStringLiteral("user");
    user.text = text;
    user.attachments = attachments;
    user.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);

    llm::Message assistant;
    assistant.id = new_message_id();
    assistant.role = QStringLiteral("assistant");
    assistant.status = QStringLiteral("streaming");
    assistant.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);

    m_session.messages.append(user);
    const int user_index = m_session.messages.size() - 1;
    m_session.messages.append(assistant);
    const int assistant_index = m_session.messages.size() - 1;
    m_session.updatedAt = QDateTime::currentDateTime();
    save_current(false);

    m_round_thinking = thinking;
    m_round_search = search;
    m_round_delay_ms = 0;
    m_file_retry_count = 0;
    m_cancel_requested = false;

    emit message_added(user_index);
    emit message_added(assistant_index);
    emit sessions_changed();

    start_round(user_index, false);
}

/**
 * @brief       重试上一条失败消息
 *
 * @return      none
 * @doxygen_sig_fp 034d241dbbf18a0b
 */
void ChatController::retry_last_message()
{
    // 找到最后一条用户消息
    int user_index = -1;
    for (int i = m_session.messages.size() - 1; i >= 0; --i) {
        if (m_session.messages.at(i).role == QLatin1String("user")) {
            user_index = i;
            break;
        }
    }
    if (user_index < 0) {
        emit status_message(QStringLiteral("没有可重试的消息"));
        return;
    }
    resend_last_user(m_round_thinking, m_round_search);
}

/**
 * @brief       使用最新开关重新发送上一条提问
 *
 * @param[in]   {thinking} bool 是否开启深度思考
 * @param[in]   {search} bool 是否开启联网搜索
 * @return      none
 * @doxygen_sig_fp 28f9eaf17793b009
 */
void ChatController::resend_last_user(bool thinking, bool search)
{
    if (m_streaming) {
        emit status_message(QStringLiteral("正在生成中，请先停止"));
        return;
    }
    if (!check_provider_ready())
        return;
    int user_index = -1;
    for (int i = m_session.messages.size() - 1; i >= 0; --i) {
        if (m_session.messages.at(i).role == QLatin1String("user")) {
            user_index = i;
            break;
        }
    }
    if (user_index < 0)
        return;

    // 重置/创建助手占位
    int assistant_index = user_index + 1;
    if (assistant_index < m_session.messages.size()
        && m_session.messages.at(assistant_index).role == QLatin1String("assistant")) {
        llm::Message &a = m_session.messages[assistant_index];
        a.blocks.clear();
        a.status = QStringLiteral("streaming");
        a.stopReason.clear();
        a.errorCode.clear();
        a.errorMessage.clear();
        a.errorRetryable = false;
        a.usage = llm::Usage();
    } else {
        llm::Message assistant;
        assistant.id = new_message_id();
        assistant.role = QStringLiteral("assistant");
        assistant.status = QStringLiteral("streaming");
        assistant.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
        m_session.messages.insert(assistant_index, assistant);
        emit message_added(assistant_index);
    }
    m_round_thinking = thinking;
    m_round_search = search;
    m_round_delay_ms = 0;
    m_file_retry_count = 0;
    m_cancel_requested = false;
    m_session.updatedAt = QDateTime::currentDateTime();
    save_current(false);
    emit message_updated(assistant_index);

    start_round(user_index, false);
}

/**
 * @brief       开始指定轮次的请求流程
 *
 * @param[in]   {user_index} int 用户消息索引
 * @param[in]   {allow_delay} bool 是否允许延迟
 * @return      none
 * @doxygen_sig_fp 370932524ddd9122
 */
void ChatController::start_round(int user_index, bool allow_delay)
{
    if (user_index < 0 || user_index >= m_session.messages.size())
        return;
    m_current_user_index = user_index;
    m_current_assistant_index = user_index + 1;
    m_block_positions.clear();
    m_waiting_uploads = false;
    m_upload_failed = false;
    m_upload_remaining = 0;
    m_upload_error.clear();
    m_upload_user_index = user_index;

    set_streaming(true);
    emit message_updated(m_current_assistant_index);

    // 附件上传只属于 DeepSeek 协议；没有本地原件的附件无法补传，只展示文件名
    const auto attachments = m_session.messages.at(user_index).attachments;
    int missing = 0;
    for (const auto &a : attachments) {
        if (a.serverId.trimmed().isEmpty() && !a.localPath.isEmpty())
            ++missing;
    }
    if (missing == 0 || !is_deepseek_selected()) {
        after_uploads_ready(user_index);
        return;
    }

    m_waiting_uploads = true;
    m_upload_remaining = missing;
    if (m_attachments) {
        for (const auto &a : attachments) {
            if (!a.serverId.trimmed().isEmpty() || a.localPath.isEmpty())
                continue;
            m_attachments->upload_attachment(
                a, [this, user_index, aid = a.id](bool ok, const llm::MessageAttachment &updated,
                                                  const QString &err) {
                    on_upload_phase_done(user_index, aid, ok, updated, err);
                });
        }
    } else {
        fail_round_without_adapter(QStringLiteral("附件管理器不可用"), QStringLiteral("FILE_ERROR"));
    }
    Q_UNUSED(allow_delay);
}

/**
 * @brief       附件上传完成后继续发起请求
 *
 * @param[in]   {user_index} int 用户消息索引
 * @return      none
 * @doxygen_sig_fp 3b671bd4eaac8874
 */
void ChatController::after_uploads_ready(int user_index)
{
    m_waiting_uploads = false;
    if (m_cancel_requested) {
        finalize_stopped();
        return;
    }
    if (m_round_delay_ms > 0) {
        m_round_timer.start(m_round_delay_ms);
        return;
    }
    begin_request_for_round(user_index);
}

/**
 * @brief       轮次重试延迟结束时继续
 *
 * @return      none
 * @doxygen_sig_fp ffcc7133ecdee51e
 */
void ChatController::on_round_delay_timeout()
{
    if (m_cancel_requested) {
        finalize_stopped();
        return;
    }
    if (m_current_user_index >= 0)
        begin_request_for_round(m_current_user_index);
}

/**
 * @brief       处理单个附件上传结果
 *
 * @param[in]   {user_index} int 用户消息索引
 * @param[in]   {attachment_id} const QString& 字符串参数
 * @param[in]   {ok} bool 是否成功输出
 * @param[in]   {updated} const llm::MessageAttachment& 更新后的附件
 * @param[in]   {error} const QString& 错误信息
 * @return      none
 * @doxygen_sig_fp 78f4e995f09a6203
 */
void ChatController::on_upload_phase_done(int user_index, const QString &attachment_id, bool ok,
                                          const llm::MessageAttachment &updated, const QString &error)
{
    if (user_index < 0 || user_index >= m_session.messages.size())
        return;
    auto &atts = m_session.messages[user_index].attachments;
    for (auto &a : atts) {
        if (a.id == attachment_id) {
            a.serverId = updated.serverId;
            a.uploadState = ok ? QStringLiteral("uploaded") : QStringLiteral("failed");
            a.uploadError = error;
            break;
        }
    }
    if (!ok && m_upload_error.isEmpty()) {
        m_upload_failed = true;
        m_upload_error = error;
    }
    // 已结束等待（例如停止时已批量取消）后到达的回调直接忽略
    if (!m_waiting_uploads)
        return;
    if (m_upload_remaining > 0)
        --m_upload_remaining;
    if (m_upload_remaining > 0)
        return;

    m_waiting_uploads = false;
    // 用户已停止：不论上传结果如何都按停止收尾，不显示上传失败
    if (m_cancel_requested) {
        finalize_stopped();
        return;
    }
    if (m_upload_failed) {
        if (m_current_assistant_index >= 0 && m_current_assistant_index < m_session.messages.size()) {
            llm::Message &a = m_session.messages[m_current_assistant_index];
            a.status = QStringLiteral("error");
            a.errorCode = QStringLiteral("FILE_ERROR");
            a.errorMessage = QStringLiteral("附件上传失败：") + m_upload_error;
            a.errorRetryable = true;
            update_assistant(m_current_assistant_index);
        }
        set_streaming(false);
        save_current();
        emit error_status(QStringLiteral("附件上传失败：") + m_upload_error);
        emit sessions_changed();
        return;
    }
    if (m_cancel_requested) {
        finalize_stopped();
        return;
    }
    after_uploads_ready(user_index);
}

/**
 * @brief       为指定轮次构建并发送请求
 *
 * @param[in]   {user_index} int 用户消息索引
 * @return      none
 * @doxygen_sig_fp 55ce1fe32316d37a
 */
void ChatController::begin_request_for_round(int user_index)
{
    if (user_index < 0 || user_index + 1 >= m_session.messages.size())
        return;
    if (!check_provider_ready()) {
        finalize_error(llm::LlmError{llm::LlmErrorCode::Auth, 0, QStringLiteral("未设置 API Key"), QString(), QString(), false});
        return;
    }
    m_current_user_index = user_index;
    m_current_assistant_index = user_index + 1;
    m_block_positions.clear();

    const ModelProvider provider = m_settings->provider(m_settings->selected_provider_id());
    const bool deepseek = is_deepseek_selected();
    llm::ChatRequest req;
    req.protocol = deepseek ? QString::fromLatin1(protocol::kDeepSeek) : provider.protocol;
    // 同一会话使用同一个 ID，供需要会话标识的网关识别
    req.sessionId = m_session.id;
    req.apiKey = effective_api_key(provider);
    req.baseUrl = deepseek ? m_settings->base_url() : provider.baseUrl;
    req.model = m_settings->selected_model();
    req.system = deepseek ? DeepSeekAdapter::default_system_prompt() : QString();
    // 深度思考与联网搜索是 DeepSeek 扩展，其他协议不发送
    req.thinking = deepseek && m_round_thinking;
    req.searchEnabled = deepseek && m_round_search;
    req.titleEnabled = deepseek && m_session.title.trimmed().isEmpty() && !m_session.titleLocked;
    req.maxTokens = m_settings->max_tokens();

    QVector<llm::Message> history;
    for (int i = 0; i < user_index; ++i)
        history.append(m_session.messages.at(i));
    const llm::Message current = m_session.messages.at(user_index);
    if (deepseek) {
        req.messages = DeepSeekAdapter::build_messages(history, current, QDate::currentDate());
        req.hasFileBlocks = DeepSeekAdapter::has_file_blocks(req.messages);
    } else {
        req.messages = DeepSeekAdapter::build_plain_messages(history, current);
    }

    set_streaming(true);
    m_adapter->send_request(req);
}

/**
 * @brief       停止当前生成并保存已生成内容
 *
 * @return      none
 * @doxygen_sig_fp 23325f7229c2a77f
 */
void ChatController::stop_generation()
{
    if (!m_streaming)
        return;
    m_cancel_requested = true;
    m_round_timer.stop();
    if (m_waiting_uploads) {
        // 取消仍在等待的上传：每个取消都会回调一次，最后一次回调中完成收尾
        if (m_attachments && m_upload_user_index >= 0 && m_upload_user_index < m_session.messages.size()) {
            const auto atts = m_session.messages.at(m_upload_user_index).attachments;
            for (const auto &a : atts) {
                if (a.serverId.trimmed().isEmpty() && !a.localPath.isEmpty())
                    m_attachments->cancel_upload(a.id);
            }
        }
        // 回调未覆盖到的情况兜底收尾，避免界面永久停在生成中
        if (m_waiting_uploads) {
            m_waiting_uploads = false;
            finalize_stopped();
        }
        return;
    }
    if (m_adapter->is_busy()) {
        m_adapter->abort_request();
        return;
    }
    finalize_stopped();
}

/**
 * @brief       收尾已停止的回复
 *
 * @return      none
 * @doxygen_sig_fp b6e455915e8ce560
 */
void ChatController::finalize_stopped()
{
    m_cancel_requested = false;
    if (m_current_assistant_index >= 0 && m_current_assistant_index < m_session.messages.size()) {
        llm::Message &a = m_session.messages[m_current_assistant_index];
        if (a.status == QLatin1String("streaming")) {
            a.status = QStringLiteral("stopped");
            a.stopReason = QStringLiteral("aborted");
            update_assistant(m_current_assistant_index);
        }
    }
    set_streaming(false);
    save_current();
    emit sessions_changed();
}

/**
 * @brief       无适配器时直接标记该轮失败
 *
 * @param[in]   {message} const QString& 提示文本
 * @param[in]   {code} const QString& 错误码或错误说明
 * @return      none
 * @doxygen_sig_fp c84beb5eaf575edd
 */
void ChatController::fail_round_without_adapter(const QString &message, const QString &code)
{
    if (m_current_assistant_index >= 0 && m_current_assistant_index < m_session.messages.size()) {
        llm::Message &a = m_session.messages[m_current_assistant_index];
        a.status = QStringLiteral("error");
        a.errorCode = code;
        a.errorMessage = message;
        a.errorRetryable = true;
        update_assistant(m_current_assistant_index);
    }
    set_streaming(false);
    save_current();
    emit error_status(message);
    emit sessions_changed();
}

/**
 * @brief       将流式块合并到当前回复
 *
 * @param[in]   {chunk} const llm::StreamChunk& 流式数据块
 * @return      none
 * @doxygen_sig_fp 73f69cc28991be1d
 */
void ChatController::on_chunk(const llm::StreamChunk &chunk)
{
    if (m_current_assistant_index < 0 || m_current_assistant_index >= m_session.messages.size())
        return;
    llm::Message &a = m_session.messages[m_current_assistant_index];

    switch (chunk.type) {
    case llm::StreamChunkType::BlockStart: {
        llm::MessageBlock b = chunk.block;
        const int pos = a.blocks.size();
        a.blocks.append(b);
        m_block_positions.insert(chunk.index, pos);
        emit message_updated(m_current_assistant_index);
        break;
    }
    case llm::StreamChunkType::TextDelta:
    case llm::StreamChunkType::ThinkingDelta:
    case llm::StreamChunkType::SignatureDelta:
    case llm::StreamChunkType::CitationDelta: {
        const int pos = find_block_position(chunk.index);
        if (pos < 0)
            break;
        llm::MessageBlock &b = a.blocks[pos];
        if (chunk.type == llm::StreamChunkType::TextDelta) {
            b.text += chunk.text;
        } else if (chunk.type == llm::StreamChunkType::ThinkingDelta) {
            b.text += chunk.text;
        } else if (chunk.type == llm::StreamChunkType::SignatureDelta) {
            b.signature += chunk.signature;
        } else if (chunk.type == llm::StreamChunkType::CitationDelta) {
            b.citations.append(chunk.citation);
        }
        emit message_updated(m_current_assistant_index);
        break;
    }
    case llm::StreamChunkType::BlockStop: {
        const int pos = find_block_position(chunk.index);
        if (pos >= 0)
            a.blocks[pos] = chunk.block;
        emit message_updated(m_current_assistant_index);
        break;
    }
    case llm::StreamChunkType::Title: {
        if (!chunk.title.trimmed().isEmpty() && !m_session.titleLocked) {
            m_session.title = chunk.title.trimmed();
            emit title_generated(m_session.title);
            emit session_updated();
        }
        break;
    }
    case llm::StreamChunkType::Usage: {
        a.usage = chunk.usage;
        break;
    }
    case llm::StreamChunkType::StopReason: {
        a.stopReason = chunk.stopReason;
        break;
    }
    default:
        break;
    }
}

/**
 * @brief       查找流式索引对应的内容块位置
 *
 * @param[in]   {stream_index} int 流式索引
 * @return      整数结果
 * @doxygen_sig_fp 7115c920579906e6
 */
int ChatController::find_block_position(int stream_index) const
{
    return m_block_positions.value(stream_index, -1);
}

/**
 * @brief       处理流式请求完成结果
 *
 * @param[in]   {blocks} const QVector<llm::MessageBlock>& 消息内容块列表
 * @param[in]   {stopReason} const QString& 结束原因
 * @param[in]   {usage} const llm::Usage& Token 用量
 * @param[in]   {title} const QString& 会话标题
 * @return      none
 * @doxygen_sig_fp b505e7a22aa45720
 */
void ChatController::on_finished(const QVector<llm::MessageBlock> &blocks, const QString &stopReason,
                                 const llm::Usage &usage, const QString &title)
{
    if (!m_streaming || m_current_assistant_index < 0
        || m_current_assistant_index >= m_session.messages.size())
        return;
    llm::Message &a = m_session.messages[m_current_assistant_index];
    a.blocks = blocks;
    a.stopReason = stopReason;
    a.usage = usage;

    if (stopReason == QLatin1String("refusal")) {
        a.status = QStringLiteral("refusal");
        a.errorCode = QStringLiteral("CONTENT_REFUSED");
        a.errorMessage = QStringLiteral("模型拒绝回答该请求。");
        a.errorRetryable = false;
    } else {
        a.status = QStringLiteral("done");
        a.errorCode.clear();
        a.errorMessage.clear();
        a.errorRetryable = false;
    }

    if (!title.trimmed().isEmpty() && !m_session.titleLocked) {
        m_session.title = title.trimmed();
        emit title_generated(m_session.title);
        emit session_updated();
    }

    m_file_retry_count = 0;
    m_cancel_requested = false;
    update_assistant(m_current_assistant_index);
    set_streaming(false);
    save_current();
    emit sessions_changed();
    if (stopReason == QLatin1String("refusal"))
        emit error_status(QStringLiteral("模型拒绝回答该请求。"));
}

/**
 * @brief       收尾失败回复并展示错误
 *
 * @param[in]   {error} const llm::LlmError& 统一错误对象
 * @return      none
 * @doxygen_sig_fp 749620abde49a653
 */
void ChatController::finalize_error(const llm::LlmError &error)
{
    if (m_current_assistant_index >= 0 && m_current_assistant_index < m_session.messages.size()) {
        llm::Message &a = m_session.messages[m_current_assistant_index];
        a.status = QStringLiteral("error");
        a.errorCode = llm::error_code_name(error.code);
        a.errorMessage = llm::error_user_message(error);
        a.errorRetryable = (error.code != llm::LlmErrorCode::ContentRefused);
        update_assistant(m_current_assistant_index);
    }
    m_cancel_requested = false;
    set_streaming(false);
    save_current();
    emit sessions_changed();
    emit error_status(llm::error_user_message(error));
}

/**
 * @brief       处理请求失败并决定是否重试
 *
 * @param[in]   {error} const llm::LlmError& 统一错误对象
 * @param[in]   {hadOutput} bool 是否已输出内容
 * @return      none
 * @doxygen_sig_fp 588b95540b6185ae
 */
void ChatController::on_failed(const llm::LlmError &error, bool hadOutput)
{
    Q_UNUSED(hadOutput);
    if (error.code == llm::LlmErrorCode::Aborted) {
        finalize_stopped();
        return;
    }
    if (error.code == llm::LlmErrorCode::FileError || error.fileRelated) {
        if (m_file_retry_count < 2) {
            handle_file_retry(error);
            return;
        }
    }
    finalize_error(error);
}

/**
 * @brief       处理 file_id 失效后的补传重试
 *
 * @param[in]   {error} const llm::LlmError& 统一错误对象
 * @return      none
 * @doxygen_sig_fp 9725f0791c1d9ed2
 */
void ChatController::handle_file_retry(const llm::LlmError &error)
{
    // 清空失效附件 serverId：报错点名 file_id 则只重置这些，否则重置本次用到的全部附件
    if (m_current_user_index < 0 || m_current_user_index >= m_session.messages.size()) {
        finalize_error(error);
        return;
    }
    const QStringList mentioned = [&]() {
        QStringList ids;
        QRegularExpression re(QStringLiteral("file_[A-Za-z0-9_-]+"));
        auto it = re.globalMatch(error.message);
        while (it.hasNext()) {
            const QString m = it.next().captured(0);
            if (!ids.contains(m))
                ids.append(m);
        }
        // 常见错误也会直接给出 "file_id":"file-xxx"
        QRegularExpression re2(QStringLiteral("file[-_][A-Za-z0-9_-]+"));
        auto it2 = re2.globalMatch(error.message);
        while (it2.hasNext()) {
            const QString m = it2.next().captured(0);
            if (!ids.contains(m))
                ids.append(m);
        }
        return ids;
    }();

    // 失效 ID 可能来自历史轮次（回放时会再次发送），因此扫描到当前轮次为止的全部附件；
    // 报错未点名任何 ID 时只重置当前轮次的附件，保持原有行为
    bool anyReset = false;
    for (int i = 0; i <= m_current_user_index; ++i) {
        for (auto &a : m_session.messages[i].attachments) {
            if (a.serverId.isEmpty())
                continue;
            const bool hit = mentioned.isEmpty() ? (i == m_current_user_index)
                                                 : mentioned.contains(a.serverId);
            if (hit) {
                a.serverId.clear();
                a.uploadState = QStringLiteral("pending");
                anyReset = true;
            }
        }
    }
    if (!anyReset) {
        finalize_error(error);
        return;
    }
    ++m_file_retry_count;
    m_round_delay_ms = (m_file_retry_count == 1) ? 1000 : 2000;
    emit status_message(QStringLiteral("附件已失效，正在重新上传并重试（第 %1 次）").arg(m_file_retry_count));

    // 重置当前助手占位
    if (m_current_assistant_index >= 0 && m_current_assistant_index < m_session.messages.size()) {
        llm::Message &a = m_session.messages[m_current_assistant_index];
        a.blocks.clear();
        a.status = QStringLiteral("streaming");
        a.stopReason.clear();
        a.errorCode.clear();
        a.errorMessage.clear();
        a.errorRetryable = false;
        a.usage = llm::Usage();
        emit message_updated(m_current_assistant_index);
    }
    save_current(false);
    start_round(m_current_user_index, true);
}

/**
 * @brief       通知界面已安排自动重试
 *
 * @param[in]   {attempt} int 当前重试次数
 * @param[in]   {delayMs} int 延迟毫秒数
 * @return      none
 * @doxygen_sig_fp d5ca1148a3fe344b
 */
void ChatController::on_retry_scheduled(int attempt, int delayMs)
{
    emit status_message(QStringLiteral("请求失败，%1 秒后进行第 %2 次重试…").arg(delayMs / 1000.0, 0, 'f', 1).arg(attempt));
}

/**
 * @brief       切换流式生成状态并通知界面
 *
 * @param[in]   {streaming} bool 是否正在流式生成
 * @return      none
 * @doxygen_sig_fp 4961e356b9eb3177
 */
void ChatController::set_streaming(bool streaming)
{
    if (m_streaming == streaming)
        return;
    m_streaming = streaming;
    emit streaming_changed(m_streaming);
}

/**
 * @brief       更新助手消息对应的界面控件
 *
 * @param[in]   {index} int 索引
 * @return      none
 * @doxygen_sig_fp 6c04b3e207915ea1
 */
void ChatController::update_assistant(int index)
{
    if (index < 0 || index >= m_session.messages.size())
        return;
    emit message_updated(index);
}

/**
 * @brief       保存当前会话（可选更新摘要时间）
 *
 * @param[in]   {touch} bool 是否更新时间戳
 * @return      none
 * @doxygen_sig_fp e1def6c5c78f642a
 */
void ChatController::save_current(bool touch)
{
    if (touch)
        m_session.updatedAt = QDateTime::currentDateTime();
    if (m_session.messages.isEmpty() && m_session.title.isEmpty() && !m_session.titleLocked)
        return; // 空会话暂不落盘
    m_store->save_session(m_session);
}

/**
 * @brief       刷新当前会话摘要元数据
 *
 * @return      none
 * @doxygen_sig_fp 6c003d5cd120b565
 */
void ChatController::refresh_session_meta()
{
    emit sessions_changed();
}