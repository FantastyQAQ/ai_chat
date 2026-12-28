/**
 * @file        main_window.h
 * @brief       主窗口接口声明：会话列表、聊天区与来源抽屉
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
#include "chat_controller.h"
#include "input_widget.h"
#include "message_list_widget.h"
#include "search_panel.h"
#include "session_list_widget.h"
#include "session_store.h"

#include <QLabel>
#include <QMainWindow>
#include <QSplitter>

class QAction;
class QToolButton;
class QResizeEvent;

/// 单行省略标签：保存完整文本并按当前可用宽度显示省略号截断版本
class ElidedLabel : public QLabel {
public:
    using QLabel::QLabel;
    /**
     * @brief       设置完整标题并按当前宽度刷新省略显示
     *
     * @param[in]   {text} const QString& 完整标题文本
     * @return      none
     * @doxygen_sig_fp 103c019411492e50
     */
    void set_full_text(const QString &text);
protected:
    /**
     * @brief       处理尺寸变化事件并重新按可用宽度截断文本
     *
     * @param[in]   {event} QResizeEvent* 尺寸变化事件对象
     * @return      none
     * @doxygen_sig_fp eae49f7ec9f96b14
     */
    void resizeEvent(QResizeEvent *event) override;
private:
    /**
     * @brief       按当前控件宽度更新省略号文本
     *
     * @return      none
     * @doxygen_sig_fp 236ad40462fb581d
     */
    void update_elide();
    QString m_full_text;
};

/// 主窗口：左侧会话列表，右侧聊天区（顶栏 + 消息列表 + 输入区）与来源抽屉
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    /**
     * @brief       构造主窗口并初始化界面与控制器
     *
     */
    explicit MainWindow(QWidget *parent = nullptr);
    /**
     * @brief       析构 MainWindow 对象
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 7e85add53ca2df76
     */
    ~MainWindow() override;

protected:
    /**
     * @brief       处理窗口关闭事件
     *
     * @param[in]   {event} QCloseEvent* 事件对象
     * @return      none
     * @doxygen_sig_fp 14552ef9f0685c39
     */
    void closeEvent(QCloseEvent *event) override;

private slots:
    /**
     * @brief       响应控制器新建会话并刷新列表
     *
     * @return      none
     * @doxygen_sig_fp 1451e40e193f8d25
     */
    void on_new_session();
    /**
     * @brief       处理会话列表选择变化
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp b4e0cc973ef6f445
     */
    void on_session_selected(const QString &id);
    /**
     * @brief       响应控制器重命名会话并刷新列表
     *
     * @param[in]   {id} const QString& 对象标识
     * @param[in]   {title} const QString& 会话标题
     * @return      none
     * @doxygen_sig_fp eb42b30673119323
     */
    void on_rename_session(const QString &id, const QString &title);
    /**
     * @brief       响应控制器批量删除会话并刷新列表
     *
     * @param[in]   {ids} const QStringList& 会话 ID 列表
     * @return      none
     * @doxygen_sig_fp b83aca7b7ebe84f0
     */
    void on_delete_sessions(const QStringList &ids);
    /**
     * @brief       响应会话置顶请求并刷新列表
     *
     * @param[in]   {id} const QString& 对象标识
     * @param[in]   {pinned} bool 是否置顶
     * @return      none
     * @doxygen_sig_fp 706a41a8790183ba
     */
    void on_pin_session(const QString &id, bool pinned);
    /**
     * @brief       信号：请求发送输入内容
     *
     * @param[in]   {text} const QString& 文本内容
     * @param[in]   {attachments} const QVector<llm::MessageAttachment>& 附件列表
     * @param[in]   {thinking} bool 是否开启深度思考
     * @param[in]   {search} bool 是否开启联网搜索
     * @return      none
     * @doxygen_sig_fp ee5bae792af4cba9
     */
    void on_send_requested(const QString &text, const QVector<llm::MessageAttachment> &attachments,
                           bool thinking, bool search);
    /**
     * @brief       信号：请求停止生成
     *
     * @return      none
     * @doxygen_sig_fp 5333361d92480a70
     */
    void on_stop_requested();
    /**
     * @brief       信号：请求添加文件
     *
     * @param[in]   {paths} const QStringList& 文件路径列表
     * @return      none
     * @doxygen_sig_fp ef33f8125a7faeaa
     */
    void on_files_added(const QStringList &paths);
    /**
     * @brief       信号：请求添加粘贴图片
     *
     * @param[in]   {image} const QImage& 图片对象
     * @return      none
     * @doxygen_sig_fp 1ebf9b7025f5ce12
     */
    void on_image_pasted(const QImage &image);
    /**
     * @brief       信号：请求移除附件
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 73f5d9d1a500574f
     */
    void on_attachment_remove_requested(const QString &id);
    /**
     * @brief       信号：请求重试上传附件
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp b3ad990611903724
     */
    void on_attachment_retry_requested(const QString &id);
    /**
     * @brief       刷新单个附件卡片状态
     *
     * @param[in]   {att} const llm::MessageAttachment& 附件对象
     * @return      none
     * @doxygen_sig_fp efb3c3c1aa906838
     */
    void on_attachment_updated(const llm::MessageAttachment &att);
    /**
     * @brief       移除附件卡片
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 380df6d636c08a30
     */
    void on_attachment_removed(const QString &id);
    /**
     * @brief       处理流式状态变化
     *
     * @param[in]   {streaming} bool 是否正在流式生成
     * @return      none
     * @doxygen_sig_fp f443342f07d53465
     */
    void on_streaming_changed(bool streaming);
    /**
     * @brief       响应会话列表变化并刷新界面
     *
     * @return      none
     * @doxygen_sig_fp cf27cd5fe96c2425
     */
    void on_sessions_changed();
    /**
     * @brief       响应会话切换并刷新界面
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 85c290bd74287747
     */
    void on_session_switched(const QString &id);
    /**
     * @brief       处理会话更新
     *
     * @return      none
     * @doxygen_sig_fp 9c7c5e2177b7d9c3
     */
    void on_session_updated();
    /**
     * @brief       向列表添加一条消息控件
     *
     * @param[in]   {index} int 索引
     * @return      none
     * @doxygen_sig_fp 702438724d1e6bb0
     */
    void on_message_added(int index);
    /**
     * @brief       刷新指定消息控件
     *
     * @param[in]   {index} int 索引
     * @return      none
     * @doxygen_sig_fp bfe26276d21f52c6
     */
    void on_message_updated(int index);
    /**
     * @brief       处理标题生成
     *
     * @param[in]   {title} const QString& 会话标题
     * @return      none
     * @doxygen_sig_fp 1adf084b3d2143dc
     */
    void on_title_generated(const QString &title);
    /**
     * @brief       处理状态消息
     *
     * @param[in]   {text} const QString& 文本内容
     * @return      none
     * @doxygen_sig_fp d0e22873510ba999
     */
    void on_status_message(const QString &text);
    /**
     * @brief       处理错误状态
     *
     * @param[in]   {text} const QString& 文本内容
     * @return      none
     * @doxygen_sig_fp e4529fc32bf99a05
     */
    void on_error_status(const QString &text);
    /**
     * @brief       信号：请求重试当前回复
     *
     * @param[in]   {index} int 索引
     * @return      none
     * @doxygen_sig_fp d58ef17438f3537d
     */
    void on_retry_requested(int index);
    /**
     * @brief       信号：请求展示来源抽屉
     *
     * @param[in]   {index} int 索引
     * @param[in]   {sources} const QVector<llm::SourceItem>& 来源列表
     * @return      none
     * @doxygen_sig_fp efe92c7a4425e0a2
     */
    void on_sources_requested(int index, const QVector<llm::SourceItem> &sources);
    /**
     * @brief       打开设置对话框
     *
     * @return      none
     * @doxygen_sig_fp 6eb9ae26754cf124
     */
    void on_open_settings();
    /**
     * @brief       响应模型选择器的切换，保存为当前模型
     *
     * @param[in]   {providerId} const QString& 提供商 ID
     * @param[in]   {model} const QString& 模型 ID
     * @return      none
     * @doxygen_sig_fp 18aa979b2fbc6cbb
     */
    void on_model_changed(const QString &providerId, const QString &model);
    /**
     * @brief       提供商列表变化后刷新模型选择器与横幅
     *
     * @return      none
     * @doxygen_sig_fp 7e165783341dd086
     */
    void on_providers_changed();
    /**
     * @brief       历史对话导入成功后重载会话列表与当前会话
     *
     * @return      none
     * @doxygen_sig_fp 42508980428bf7b1
     */
    void on_history_imported();
    /**
     * @brief       按当前设置刷新模型选择器
     *
     * @return      none
     * @doxygen_sig_fp b9a13f311e43ddcb
     */
    void refresh_model_choices();
    /**
     * @brief       打开关于对话框
     *
     * @return      none
     * @doxygen_sig_fp 3e061db1cb110396
     */
    void on_show_about();
    /**
     * @brief       打开在线更新窗口（模态）
     *
     * @return      none
     * @doxygen_sig_fp e462a684b7efa89c
     */
    void on_show_online_update();
    /**
     * @brief       非模态打开「更新说明」窗口
     *
     * @return      none
     * @doxygen_sig_fp 7d9fee3df49b19fc
     */
    void on_show_update_notes();
    /**
     * @brief       关闭来源抽屉
     *
     * @return      none
     * @doxygen_sig_fp 07f9a5540006365d
     */
    void on_search_panel_close();
    /**
     * @brief       切换左侧会话栏显示状态
     *
     * @param[in]   {checked} bool 是否勾选
     * @return      none
     * @doxygen_sig_fp 217e044fcc925b78
     */
    void on_toggle_sessions(bool checked);
    /**
     * @brief       响应深度思考开关变化
     *
     * @param[in]   {checked} bool 是否勾选
     * @return      none
     * @doxygen_sig_fp 9fd8869e9c5b0a8a
     */
    void on_thinking_changed(bool checked);
    /**
     * @brief       响应联网搜索开关变化
     *
     * @param[in]   {checked} bool 是否勾选
     * @return      none
     * @doxygen_sig_fp 048e77d9612440d8
     */
    void on_search_changed(bool checked);

private:
    /**
     * @brief       搭建主窗口界面
     *
     * @return      none
     * @doxygen_sig_fp f70777bae777c6a3
     */
    void setup_ui();
    /**
     * @brief       创建菜单与动作
     *
     * @return      none
     * @doxygen_sig_fp 602b40ca69439550
     */
    void setup_menu();
    /**
     * @brief       应用窗口的浅色样式表
     *
     * @return      none
     * @doxygen_sig_fp cb43d05592b272b9
     */
    void apply_style();
    /**
     * @brief       重新加载会话列表
     *
     * @return      none
     * @doxygen_sig_fp 8e1ecf1f5e8e0d1e
     */
    void refresh_sessions();
    /**
     * @brief       将指定会话加载到界面
     *
     * @return      none
     * @doxygen_sig_fp 5ea16eb31a21e919
     */
    void load_session_into_ui();
    /**
     * @brief       更新窗口标题
     *
     * @return      none
     * @doxygen_sig_fp 635ea5a1779354cd
     */
    void update_window_title();

    /**
     * @brief       更新聊天顶栏中显示的当前会话标题
     *
     * @return      none
     * @doxygen_sig_fp c8d533601c435ca6
     */
    void update_header_title();
    /**
     * @brief       刷新 API Key 缺失提示条
     *
     * @return      none
     * @doxygen_sig_fp d8d9c4d49ae79406
     */
    void update_api_banner();
    /**
     * @brief       显示来源抽屉并填充来源
     *
     * @param[in]   {show} bool 是否显示
     * @return      none
     * @doxygen_sig_fp 36f48c4d0d5b867b
     */
    void show_search_panel(bool show);
    /**
     * @brief       启动新进程并退出当前应用（用于数据目录迁移后生效）
     *
     * @return      none
     * @doxygen_sig_fp abae4be57aad77f4
     */
    void restart_application();

    AppSettings *m_settings = nullptr;
    SessionStore *m_store = nullptr;
    AttachmentManager *m_attachments = nullptr;
    ChatController *m_controller = nullptr;

    SessionListWidget *m_session_list = nullptr;
    MessageListWidget *m_message_list = nullptr;
    InputWidget *m_input = nullptr;
    SearchPanel *m_search_panel = nullptr;
    QSplitter *m_main_splitter = nullptr;
    QSplitter *m_right_splitter = nullptr;
    QLabel *m_api_banner = nullptr;
    ElidedLabel *m_header_title = nullptr;      ///< 聊天顶栏当前会话标题
    QToolButton *m_sidebar_button = nullptr;    ///< 顶栏左侧会话栏开关按钮
    QAction *m_toggle_sessions_action = nullptr; ///< 「显示会话列表」动作（菜单与顶栏按钮共用勾选状态）
    QWidget *m_updateNotesWnd = nullptr; ///< 更新说明窗口（WA_DeleteOnClose）
    bool m_switching_session = false;
};