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
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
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

/**
 * @brief       判断字符串是否可安全作为附件目录名（无分隔符与 ..）
 * @param[in]   {name} const QString& 目录名
 * @return      是否安全
 * @doxygen_sig_fp 3818a271ee5511ee
 */
bool is_safe_dir_name(const QString &name)
{
    return !name.isEmpty() && name != QLatin1String(".") && name != QLatin1String("..")
           && !name.contains(QLatin1String("..")) && !name.contains(QLatin1Char('/'))
           && !name.contains(QLatin1Char('\\'));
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

    // 实时 Token 统计：生成中约 10 Hz 刷新快照，空闲时由状态切换一次性通知
    m_token_stats_timer.setInterval(100);
    connect(&m_token_stats_timer, &QTimer::timeout, this, [this]() { emit_token_stats(); });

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
    // 启动加载前先恢复可能因上次导入中断而遗留的孤儿备份目录
    m_store->recover_interrupted_backups();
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
            sync_session_token_stats();
            return;
        }
    }
    m_session = m_store->create_session();
    m_settings->set_last_session_id(m_session.id);
    emit sessions_changed();
    emit session_switched(m_session.id);
    emit session_updated();
    sync_session_token_stats();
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
    sync_session_token_stats();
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
    sync_session_token_stats();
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
    for (const QString &id : ids) {
        if (!SessionStore::check_safe_id(id))
            continue;
        Session target;
        bool loaded = false;
        if (id == m_session.id) {
            target = m_session;
            loaded = true;
        } else {
            loaded = m_store->load_session(id, &target);
        }
        // 删除会话前先清理其引用的本地附件目录与远端文件，再删除会话 JSON
        if (loaded)
            cleanup_session_attachments(target);
        m_store->delete_session(id);
    }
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
                sync_session_token_stats();
                return;
            }
        }
        m_session = m_store->create_session();
        m_settings->set_last_session_id(m_session.id);
        emit session_switched(m_session.id);
        emit session_updated();
        emit sessions_changed();
        sync_session_token_stats();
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
 * @brief       检查当前选中的提供商是否存在且可发送（协议、API Key、根地址与模型）
 *
 * @return      判断结果
 * @doxygen_sig_fp 87b3a5e2769b0f0a
 */
bool ChatController::check_provider_ready()
{
    const ModelProvider p = m_settings->provider(m_settings->selected_provider_id());
    // DeepSeek 账号等提供商可在模型页删除，选中项可能已不存在，先提示重新选择模型
    if (p.id.isEmpty()) {
        emit error_status(QStringLiteral("请先在“设置 → 模型”中添加并选择一个模型。"));
        return false;
    }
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
 * @brief       当前选中的提供商是否为 DeepSeek 账号（按 ID 或协议判断，文件上传与联网工具仅支持该协议）
 *
 * @return      判断结果
 * @doxygen_sig_fp 744f3762edcda435
 */
bool ChatController::is_deepseek_selected() const
{
    const ModelProvider p = m_settings->provider(m_settings->selected_provider_id());
    // 按账号 ID 或协议判断，空配置（无提供商/已删除）不再按 DeepSeek 处理
    return p.id == QLatin1String("deepseek") || p.protocol == QLatin1String(protocol::kDeepSeek);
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
        // 非 DeepSeek 协议参考 deepseek-harness pi-ai：图片以 base64 内联内容块随消息发送，不再走文件上传；
        // 文档类附件目前仅 DeepSeek 账号协议支持，遇到时明确拒绝，避免静默丢弃
        for (const auto &a : attachments) {
            if (!a.isImage) {
                emit error_status(QStringLiteral("当前模型仅支持图片附件，请移除文件附件或切换到 DeepSeek 账号。"));
                return;
            }
            if (a.localPath.trimmed().isEmpty() || !QFileInfo::exists(a.localPath)) {
                emit error_status(QStringLiteral("图片文件不存在，请重新添加图片后再发送：%1").arg(a.name));
                return;
            }
        }
    }
    // deepseek-v4-pro 官方元数据标明输入模态只有 text，图片附件无法识别，提前拦截避免无效上传；
    // 该限制仅针对 DeepSeek 账号协议，自定义/第三方模型由服务端按自身能力判断
    if (!attachments.isEmpty() && is_deepseek_selected()
        && !DeepSeekAdapter::supports_deepseek_extensions(m_settings->selected_model())) {
        for (const auto &a : attachments) {
            if (a.isImage) {
                emit error_status(QStringLiteral("当前模型不支持图片附件，请切换 deepseek-flash 或移除图片。"));
                return;
            }
        }
    }

    llm::Message user;
    user.id = new_message_id();
    user.role = QStringLiteral("user");
    user.text = text;
    user.attachments = attachments;
    user.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    user.latestReminder = DeepSeekAdapter::latest_reminder_text(QDate::currentDate());

    llm::Message assistant;
    assistant.id = new_message_id();
    assistant.role = QStringLiteral("assistant");
    assistant.status = QStringLiteral("streaming");
    assistant.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
    assistant.latestReminder = user.latestReminder;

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

    resend_user_round(user_index, thinking, search);
}

/**
 * @brief       按消息下标重试指定轮次（仅允许最后一轮）
 * @param[in]   {message_index} int 助手消息下标（兼容用户消息下标）
 * @return      none
 * @doxygen_sig_fp 1c43059f3cf5af43
 */
void ChatController::retry_message(int message_index)
{
    if (m_streaming) {
        emit status_message(QStringLiteral("正在生成中，请先停止"));
        return;
    }
    if (!check_provider_ready())
        return;

    const int user_index = resolve_retry_user_index(message_index);
    if (user_index < 0) {
        emit status_message(QStringLiteral("没有可重试的消息"));
        return;
    }
    // 防误伤安全门：非最后一轮直接拒绝，绝不修改其它轮消息
    if (!check_last_round(user_index)) {
        emit status_message(QStringLiteral("只能重试最后一轮提问，避免覆盖后续对话"));
        return;
    }
    resend_user_round(user_index, m_round_thinking, m_round_search);
}

/**
 * @brief       解析重试入口的消息下标为对应的用户消息下标
 * @param[in]   {message_index} int 消息下标
 * @return      用户消息下标，不合法时返回 -1
 * @doxygen_sig_fp 25606c61a87e72d4
 */
int ChatController::resolve_retry_user_index(int message_index) const
{
    const int count = m_session.messages.size();
    if (message_index < 0 || message_index >= count)
        return -1;
    const QString role = m_session.messages.at(message_index).role;
    if (role == QLatin1String("assistant")) {
        const int prev = message_index - 1;
        if (prev >= 0 && m_session.messages.at(prev).role == QLatin1String("user"))
            return prev;
        return -1;
    }
    if (role == QLatin1String("user"))
        return message_index;
    return -1;
}

/**
 * @brief       判断指定用户消息是否属于当前最后一轮
 * @param[in]   {user_index} int 用户消息下标
 * @return      是最后一轮返回 true
 * @doxygen_sig_fp 5d1261e42953758a
 */
bool ChatController::check_last_round(int user_index) const
{
    const int count = m_session.messages.size();
    if (user_index < 0 || user_index >= count)
        return false;
    if (m_session.messages.at(user_index).role != QLatin1String("user"))
        return false;
    // 允许 user 本身就是最后一条消息（尚无回复），或其后紧跟的 assistant 是最后一条消息
    if (user_index == count - 1)
        return true;
    return user_index + 1 == count - 1
           && m_session.messages.at(user_index + 1).role == QLatin1String("assistant");
}

/**
 * @brief       重置指定轮次的助手占位并使用给定开关重新发起该轮请求
 * @param[in]   {user_index} int 用户消息下标
 * @param[in]   {thinking} bool 是否开启深度思考
 * @param[in]   {search} bool 是否开启联网搜索
 * @return      none
 * @doxygen_sig_fp 0de53626b97c9b92
 */
void ChatController::resend_user_round(int user_index, bool thinking, bool search)
{
    // 重置/创建助手占位
    const int assistant_index = user_index + 1;
    const QString reminder = DeepSeekAdapter::latest_reminder_text(QDate::currentDate());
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
        a.latestReminder = reminder;
    } else {
        llm::Message assistant;
        assistant.id = new_message_id();
        assistant.role = QStringLiteral("assistant");
        assistant.status = QStringLiteral("streaming");
        assistant.createdAt = QDateTime::currentDateTime().toString(Qt::ISODateWithMs);
        assistant.latestReminder = reminder;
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

    // 附件上传只属于 DeepSeek 协议；历史轮被重置 serverId 的附件同样需要在本次请求前补齐，
    // 因此扫描 0..user_index 内所有 serverId 为空且本地原件存在的附件，按附件 ID 去重
    struct PendingUpload {
        int msg_index;
        QString msg_id;
        llm::MessageAttachment att;
    };
    QVector<PendingUpload> pending;
    QSet<QString> seen_ids;
    for (int i = 0; i <= user_index; ++i) {
        const llm::Message &m = m_session.messages.at(i);
        for (const auto &a : m.attachments) {
            if (!a.serverId.trimmed().isEmpty() || a.localPath.isEmpty())
                continue;
            if (!a.id.isEmpty() && seen_ids.contains(a.id))
                continue;
            seen_ids.insert(a.id);
            pending.append({i, m.id, a});
        }
    }
    if (pending.isEmpty() || !is_deepseek_selected()) {
        after_uploads_ready(user_index);
        return;
    }

    m_waiting_uploads = true;
    m_upload_remaining = pending.size();
    const QString session_id = m_session.id;
    if (m_attachments) {
        for (const PendingUpload &item : pending) {
            const int msg_index = item.msg_index;
            const QString msg_id = item.msg_id;
            const QString aid = item.att.id;
            m_attachments->upload_attachment(
                item.att, [this, session_id, msg_index, msg_id, aid](bool ok, const llm::MessageAttachment &updated,
                                                                    const QString &err) {
                    on_upload_phase_done(session_id, msg_index, msg_id, aid, ok, updated, err);
                });
        }
    } else {
        m_waiting_uploads = false;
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
 * @doxygen_sig_fp fb18d05bbdb8f1b0
 * @param[in]   {session_id} const QString& 发起上传时的会话 ID
 * @param[in]   {msg_index} int 附件所属消息下标
 * @param[in]   {message_id} const QString& 附件所属消息 ID
 */
void ChatController::on_upload_phase_done(const QString &session_id, int msg_index, const QString &message_id,
                                          const QString &attachment_id, bool ok,
                                          const llm::MessageAttachment &updated, const QString &error)
{
    // 已结束等待（例如停止或超时后已批量取消）、或用户已切换会话时，迟到回调直接忽略，不写会话数据
    if (!m_waiting_uploads || session_id != m_session.id)
        return;

    // 校验消息下标与消息 ID 一致后，把上传结果写回所属消息（可能是历史轮），而非一律写当前轮
    const bool msg_valid = msg_index >= 0 && msg_index < m_session.messages.size()
                           && m_session.messages.at(msg_index).id == message_id;
    if (msg_valid) {
        auto &atts = m_session.messages[msg_index].attachments;
        for (auto &a : atts) {
            if (a.id == attachment_id) {
                a.serverId = ok ? updated.serverId : QString();
                a.uploadState = ok ? QStringLiteral("uploaded") : QStringLiteral("failed");
                a.uploadError = error;
                break;
            }
        }
        save_current(false);
    }
    if (!ok && m_upload_error.isEmpty()) {
        m_upload_failed = true;
        m_upload_error = error;
    }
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
    after_uploads_ready(m_current_user_index);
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
    // deepseek-v4-pro 等模型不支持联网工具、自动标题与 latest_reminder，按普通对话组包（实测官方接口约束）
    const bool deepseek_ext = deepseek && DeepSeekAdapter::supports_deepseek_extensions(req.model);
    req.searchEnabled = deepseek_ext && m_round_search;
    req.titleEnabled = deepseek_ext && m_session.title.trimmed().isEmpty() && !m_session.titleLocked;
    req.maxTokens = m_settings->max_tokens();

    QVector<llm::Message> history;
    for (int i = 0; i < user_index; ++i)
        history.append(m_session.messages.at(i));
    const llm::Message current = m_session.messages.at(user_index);
    if (deepseek_ext) {
        req.messages = DeepSeekAdapter::build_messages(history, current, QDate::currentDate());
    } else if (deepseek) {
        // deepseek-v4-pro 不支持工具/标题/reminder/图片，但支持 document 文件块
        req.messages = DeepSeekAdapter::build_basic_messages(history, current);
    } else {
        req.messages = DeepSeekAdapter::build_plain_messages(history, current, req.protocol);
    }
    req.hasFileBlocks = DeepSeekAdapter::has_file_blocks(req.messages);

    set_streaming(true);
    m_stream_tool_info.clear();
    m_tool_start_ms.clear();
    m_step_tool_ms = 0;
    m_token_stats.begin_step(QDateTime::currentMSecsSinceEpoch());
    m_token_stats_timer.start();
    emit_token_stats();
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
        // 取消仍在等待的上传（覆盖 0..m_upload_user_index 内补传的历史附件）：
        // 每个取消都会回调一次，最后一次回调中完成收尾
        if (m_attachments && m_upload_user_index >= 0 && m_upload_user_index < m_session.messages.size()) {
            for (int i = 0; i <= m_upload_user_index; ++i) {
                const auto atts = m_session.messages.at(i).attachments;
                for (const auto &a : atts) {
                    if (a.serverId.trimmed().isEmpty() && !a.localPath.isEmpty())
                        m_attachments->cancel_upload(a.id);
                }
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
    finish_token_stats_step();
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
    finish_token_stats_step();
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

    const qint64 now_ms = QDateTime::currentMSecsSinceEpoch();
    switch (chunk.type) {
    case llm::StreamChunkType::BlockStart: {
        llm::MessageBlock b = chunk.block;
        const int pos = a.blocks.size();
        a.blocks.append(b);
        m_block_positions.insert(chunk.index, pos);
        if (!b.name.isEmpty())
            m_stream_tool_info.insert(chunk.index, qMakePair(b.id, b.name));
        // 服务端工具调用：记录发起时刻，结果块到达时累计工具耗时（对应 sessionStats.toolMs）
        if (b.type == QLatin1String("server_tool_use") && !b.id.isEmpty()) {
            m_tool_start_ms.insert(b.id, now_ms);
        } else if (!b.toolUseId.isEmpty() && m_tool_start_ms.contains(b.toolUseId)) {
            m_step_tool_ms += qMax<qint64>(0, now_ms - m_tool_start_ms.take(b.toolUseId));
        }
        emit message_updated(m_current_assistant_index);
        break;
    }
    case llm::StreamChunkType::TextDelta:
    case llm::StreamChunkType::ThinkingDelta:
    case llm::StreamChunkType::SignatureDelta:
    case llm::StreamChunkType::CitationDelta: {
        if (chunk.type == llm::StreamChunkType::TextDelta) {
            TokenStatsDelta delta;
            delta.kind = TokenStatsDelta::Kind::Text;
            delta.text = chunk.text;
            m_token_stats.fold_delta(delta, now_ms);
        } else if (chunk.type == llm::StreamChunkType::ThinkingDelta) {
            TokenStatsDelta delta;
            delta.kind = TokenStatsDelta::Kind::Reasoning;
            delta.text = chunk.text;
            m_token_stats.fold_delta(delta, now_ms);
        }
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
    case llm::StreamChunkType::InputJsonDelta: {
        // 工具调用参数片段同样计入输出 token，按块 index 还原工具名与 ID
        const QPair<QString, QString> info = m_stream_tool_info.value(chunk.index);
        TokenStatsDelta delta;
        delta.kind = TokenStatsDelta::Kind::ToolCall;
        delta.id = info.first.isEmpty() ? QString::number(chunk.index) : info.first;
        delta.name = info.second;
        delta.text = chunk.partialJson;
        m_token_stats.fold_delta(delta, now_ms);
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
        m_token_stats.fold_usage(chunk.usage.outputTokens);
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
    finish_token_stats_step();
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
    finish_token_stats_step();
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
    if (error.code == llm::LlmErrorCode::Aborted) {
        finalize_stopped();
        return;
    }
    // 仅在尚未产生输出、属于 file_id 失效错误且未超过重传次数上限时才补传重试
    if (!hadOutput && (error.code == llm::LlmErrorCode::FileError || error.fileRelated)
        && m_file_retry_count < 2) {
        handle_file_retry(error);
        return;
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
        auto append_id = [&ids](const QString &id) {
            if (!ids.contains(id))
                ids.append(id);
        };
        // 优先匹配 DeepSeek 标准 file-api-xxx 形式的服务端文件 ID
        QRegularExpression re(QStringLiteral("file-api-[A-Za-z0-9_-]+"));
        auto it = re.globalMatch(error.message);
        while (it.hasNext())
            append_id(it.next().captured(0));
        // 兼容通用 file-xxx / file_xxx，但过滤 "invalid file_id" 文案里的字面量 file_id
        QRegularExpression re2(QStringLiteral("file[-_][A-Za-z0-9_-]+"));
        auto it2 = re2.globalMatch(error.message);
        while (it2.hasNext()) {
            const QString m = it2.next().captured(0);
            if (m.compare(QLatin1String("file_id"), Qt::CaseInsensitive) == 0
                || m.compare(QLatin1String("file-id"), Qt::CaseInsensitive) == 0)
                continue;
            append_id(m);
        }
        return ids;
    }();

    // 失效 ID 可能来自历史轮次（回放时会再次发送），因此扫描 0..m_current_user_index 的 user 消息附件。
    // 报错点名的 ID 若能匹配到本地现有 serverId，只重置匹配的附件；未点名或一个都没匹配上时，
    // 重置本次请求范围内（0..m_current_user_index）所有 serverId 非空的附件。
    QSet<QString> mentioned_set;
    bool mentioned_matches_local = false;
    for (int i = 0; i <= m_current_user_index; ++i) {
        if (m_session.messages.at(i).role != QLatin1String("user"))
            continue;
        for (const auto &a : m_session.messages.at(i).attachments) {
            if (a.serverId.isEmpty())
                continue;
            if (mentioned.contains(a.serverId)) {
                mentioned_set.insert(a.serverId);
                mentioned_matches_local = true;
            }
        }
    }
    const bool reset_all = mentioned.isEmpty() || !mentioned_matches_local;

    bool anyReset = false;
    for (int i = 0; i <= m_current_user_index; ++i) {
        if (m_session.messages.at(i).role != QLatin1String("user"))
            continue;
        for (auto &a : m_session.messages[i].attachments) {
            if (a.serverId.isEmpty())
                continue;
            const bool hit = reset_all || mentioned_set.contains(a.serverId);
            if (hit) {
                a.serverId.clear();
                a.uploadState = QStringLiteral("pending");
                a.uploadError.clear();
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
 * @brief       获取当前会话的实时 Token 统计快照
 *
 * @return      实时统计快照
 * @doxygen_sig_fp daef7985074e8730
 */
LiveTokenStatsSnapshot ChatController::token_stats_snapshot()
{
    LiveTokenStatsSnapshot snap = m_token_stats.snapshot(QDateTime::currentMSecsSinceEpoch());
    fill_session_totals(&snap);
    return snap;
}

/**
 * @brief       把当前会话的全会话统计与 token 用量填入快照
 *
 * @param[in,out] {snap} LiveTokenStatsSnapshot* 快照
 * @return      none
 * @doxygen_sig_fp 34989e46ffc2d147
 */
void ChatController::fill_session_totals(LiveTokenStatsSnapshot *snap) const
{
    snap->session_stats = SessionStatsTotals();
    snap->token_usage = TokenUsageTotals();
    bool open_turn = false;
    for (const llm::Message &m : m_session.messages) {
        if (m.role == QLatin1String("user")) {
            open_turn = true;
            continue;
        }
        if (m.role != QLatin1String("assistant"))
            continue;
        snap->token_usage.uncached_input_tokens += m.usage.inputTokens;
        snap->token_usage.output_tokens += m.usage.outputTokens;
        snap->token_usage.cache_read_tokens += m.usage.cacheReadTokens;
        snap->token_usage.cache_write_tokens += m.usage.cacheCreationTokens;
        if (m.status == QLatin1String("streaming"))
            continue;
        snap->session_stats.steps += 1;
        if (open_turn) {
            snap->session_stats.turns += 1;
            open_turn = false;
        }
        snap->session_stats.llm_ms += m.llmMs;
        snap->session_stats.tool_ms += m.toolMs;
        if (m.firstTokenDelayMs >= 0) {
            snap->session_stats.ttft_ms += m.firstTokenDelayMs;
            snap->session_stats.ttft_steps += 1;
        }
        snap->session_stats.decode_ms += m.decodeMs;
        snap->session_stats.decode_tokens += m.decodeTokens;
    }
}

/**
 * @brief       发出一次当前实时 Token 统计快照
 *
 * @return      none
 * @doxygen_sig_fp 7017dfdd58aa3d52
 */
void ChatController::emit_token_stats()
{
    emit token_stats_updated(token_stats_snapshot());
}

/**
 * @brief       结束当前步骤的实时 Token 统计并冻结结算
 *
 * @return      none
 * @doxygen_sig_fp 771c1239c33f3edc
 */
void ChatController::finish_token_stats_step()
{
    m_token_stats_timer.stop();
    const bool step_updated = m_token_stats.has_active_step() && m_token_stats.active_has_output();
    m_token_stats.end_step(QDateTime::currentMSecsSinceEpoch());
    const TokenStatsSettled settled = m_token_stats.last_settled();
    if (m_current_assistant_index >= 0 && m_current_assistant_index < m_session.messages.size()
        && m_session.messages.at(m_current_assistant_index).role == QLatin1String("assistant")) {
        llm::Message &a = m_session.messages[m_current_assistant_index];
        if (step_updated && settled.valid) {
            a.llmMs = qMax<qint64>(0, settled.end_ms - settled.start_ms);
            a.toolMs = m_step_tool_ms;
            if (settled.has_first_token) {
                a.firstTokenDelayMs = qMax<qint64>(0, settled.first_token_ms - settled.start_ms);
                if (settled.has_actual) {
                    a.decodeMs = qMax<qint64>(0, settled.end_ms - settled.first_token_ms);
                    a.decodeTokens = settled.actual_tokens;
                }
            }
        }
    }
    m_tool_start_ms.clear();
    m_step_tool_ms = 0;
    if (m_token_stats.last_settled().valid)
        m_session_token_settled.insert(m_session.id, m_token_stats.last_settled());
    emit_token_stats();
}

/**
 * @brief       切换会话时恢复该会话上次结算的 Token 统计
 *
 * @return      none
 * @doxygen_sig_fp 2570284ad15e0ee0
 */
void ChatController::sync_session_token_stats()
{
    if (m_streaming)
        return;
    m_token_stats.reset_active();
    m_token_stats.set_last_settled(m_session_token_settled.value(m_session.id));
    emit_token_stats();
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

/**
 * @brief       安全清理已删除会话引用的本地附件目录与远端文件
 *
 * 本地目录必须位于附件根目录（<数据目录>/attachments）之下且目录名等于附件 id 才允许递归删除；
 * 单个 localPath 文件仅在确认位于附件根目录内的子目录中时才单文件删除，绝不直接对任意 localPath 递归删除。
 * @param[in]   {session} const Session& 被删除的会话对象
 * @return      none
 * @doxygen_sig_fp e2d4e48490d8a851
 */
void ChatController::cleanup_session_attachments(const Session &session)
{
    QSet<QString> server_ids;
    QString root_abs;
    if (m_attachments) {
        root_abs = QDir::cleanPath(QFileInfo(m_attachments->attachments_dir()).absoluteFilePath());
    }

    for (const llm::Message &m : session.messages) {
        for (const llm::MessageAttachment &att : m.attachments) {
            if (!att.serverId.trimmed().isEmpty())
                server_ids.insert(att.serverId.trimmed());

            if (root_abs.isEmpty() || !is_safe_dir_name(att.id))
                continue;
            const QString att_dir = QDir(root_abs).filePath(att.id);
            const QFileInfo dir_info(att_dir);
            const QString dir_clean = QDir::cleanPath(dir_info.absoluteFilePath());
            // 双重确认目录父路径就是附件根目录、目录名就是附件 ID
            if (dir_info.absolutePath() != root_abs || dir_info.fileName() != att.id)
                continue;
            if (!dir_clean.startsWith(root_abs + QLatin1Char('/')))
                continue;
            QDir(dir_clean).removeRecursively();
        }
    }

    // 服务端文件尽力发送 DELETE（不依赖附件仍在草稿任务列表中）
    if (m_attachments) {
        for (const QString &sid : server_ids)
            m_attachments->remove_server_file(sid);
    }
}