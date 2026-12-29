/**
 * @file        main_window.cpp
 * @brief       主窗口实现：界面搭建、会话操作与信号连接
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
#include "main_window.h"

#include "about_dialog.h"
#include "app_info.h"
#include "llm/deepseek_adapter.h"
#include "online_update_dialog.h"
#include "settings_dialog.h"
#include "theme.h"
#include "update_applier.h"
#include "update_notes_dialog.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProcess>
#include <QResizeEvent>
#include <QStatusBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>

namespace {

/**
 * @brief       绘制会话栏开关图标（圆角面板轮廓 + 左侧分隔线）
 *
 * @return      16x16 图标
 * @doxygen_sig_fp 4be3cc396be7f214
 */
QIcon make_sidebar_icon()
{
    QPixmap pix(16, 16);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor color = Theme::color(QStringLiteral("#57606a"));
    painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(1.5, 2.5, 13, 11), 2, 2);
    painter.drawLine(QPointF(5.5, 4.2), QPointF(5.5, 11.8));
    return QIcon(pix);
}

/**
 * @brief       绘制主题切换图标（浅色模式显示月亮，深色模式显示太阳）
 *
 * @param[in]   {dark} bool 当前是否深色主题
 * @return      16x16 图标
 * @doxygen_sig_fp 1349fc1ff931eadb
 */
QIcon make_theme_toggle_icon(bool dark)
{
    QPixmap pix(16, 16);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor color = Theme::color(QStringLiteral("#57606a"));
    QPen pen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    if (dark) {
        // 深色模式显示太阳，点击切回浅色
        painter.drawEllipse(QPointF(8.0, 8.0), 3.1, 3.1);
        for (int i = 0; i < 8; ++i) {
            const double angle = i * 3.14159265358979323846 / 4.0;
            const double cx = std::cos(angle);
            const double sy = std::sin(angle);
            painter.drawLine(QPointF(8.0 + cx * 4.8, 8.0 + sy * 4.8),
                             QPointF(8.0 + cx * 6.6, 8.0 + sy * 6.6));
        }
    } else {
        // 浅色模式显示月亮，点击切到深色
        QPainterPath moon;
        moon.addEllipse(QPointF(8.0, 8.0), 5.2, 5.2);
        QPainterPath cut;
        cut.addEllipse(QPointF(10.4, 6.4), 4.4, 4.4);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(moon.subtracted(cut));
    }
    return QIcon(pix);
}

} // namespace

/**
 * @brief       设置完整标题文本并刷新省略显示与提示
 *
 * @param[in]   {text} const QString& 完整标题文本
 * @return      none
 * @doxygen_sig_fp 7beffb4b80abf446
 */
void ElidedLabel::set_full_text(const QString &text)
{
    m_full_text = text;
    setToolTip(text);
    update_elide();
}

/**
 * @brief       尺寸变化时重新按可用宽度截断文本
 *
 * @param[in]   {event} QResizeEvent* 尺寸变化事件对象
 * @return      none
 * @doxygen_sig_fp 271fcc6aa8185f44
 */
void ElidedLabel::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    update_elide();
}

/**
 * @brief       按当前宽度生成省略文本且避免重复 setText
 *
 * @return      none
 * @doxygen_sig_fp b2f1dc7d72a389ea
 */
void ElidedLabel::update_elide()
{
    const int w = width() - 4;
    const QString shown = w > 10
        ? fontMetrics().elidedText(m_full_text, Qt::ElideRight, w)
        : m_full_text;
    if (QLabel::text() != shown)
        QLabel::setText(shown);
}

/**
 * @brief       构造主窗口并初始化界面
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 755a2b28c15df9d3
 */
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    m_settings = new AppSettings(this);
    m_store = new SessionStore(m_settings->data_dir());
    m_attachments = new AttachmentManager(m_settings, this);
    m_controller = new ChatController(m_settings, m_store, m_attachments, this);

    setWindowTitle(QString::fromLatin1(APP_FULL_TITLE));
    setWindowIcon(QIcon(QStringLiteral(":/icon/app_256.ico")));
    resize(1120, 760);
    setMinimumSize(760, 520);

    setup_ui();
    setup_menu();
    apply_style();

    // 恢复窗口状态
    if (!m_settings->window_geometry().isEmpty())
        restoreGeometry(m_settings->window_geometry());
    if (!m_settings->window_state().isEmpty())
        m_main_splitter->restoreState(m_settings->window_state());

    m_input->set_thinking_checked(m_settings->thinking_default());
    m_input->set_search_checked(m_settings->search_default());

    connect(m_controller, &ChatController::sessions_changed, this, &MainWindow::on_sessions_changed);
    connect(m_controller, &ChatController::session_switched, this, &MainWindow::on_session_switched);
    connect(m_controller, &ChatController::session_updated, this, &MainWindow::on_session_updated);
    connect(m_controller, &ChatController::message_added, this, &MainWindow::on_message_added);
    connect(m_controller, &ChatController::message_updated, this, &MainWindow::on_message_updated);
    connect(m_controller, &ChatController::streaming_changed, this, &MainWindow::on_streaming_changed);
    connect(m_controller, &ChatController::title_generated, this, &MainWindow::on_title_generated);
    connect(m_controller, &ChatController::status_message, this, &MainWindow::on_status_message);
    connect(m_controller, &ChatController::error_status, this, &MainWindow::on_error_status);
    connect(m_controller, &ChatController::token_stats_updated, this,
            [this](const LiveTokenStatsSnapshot &snapshot) { m_input->set_token_stats_snapshot(snapshot); });

    connect(m_attachments, &AttachmentManager::attachment_updated, this, &MainWindow::on_attachment_updated);
    connect(m_attachments, &AttachmentManager::attachment_removed, this, &MainWindow::on_attachment_removed);

    m_controller->load_initial();

    if (m_settings->sider_collapsed())
        m_session_list->hide();
    update_api_banner();
    m_input->set_token_stats_snapshot(m_controller->token_stats_snapshot());
    m_input->focus_input();
}

/**
 * @brief       析构 MainWindow 对象
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp a84ef10cd3716d34
 */
MainWindow::~MainWindow() = default;

/**
 * @brief       搭建主窗口界面
 *
 * @return      none
 * @doxygen_sig_fp 86fc58ce8be6edb3
 */
void MainWindow::setup_ui()
{
    QWidget *central = new QWidget(this);
    central->setObjectName(QStringLiteral("centralRoot"));
    QHBoxLayout *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    m_main_splitter = new QSplitter(Qt::Horizontal, central);
    m_main_splitter->setObjectName(QStringLiteral("mainSplitter"));
    // 2px 分隔条配合悬停变色，比 1px 更容易点中拖动
    m_main_splitter->setHandleWidth(2);
    m_main_splitter->setChildrenCollapsible(false);

    m_session_list = new SessionListWidget(m_main_splitter);
    m_main_splitter->addWidget(m_session_list);

    m_right_splitter = new QSplitter(Qt::Horizontal, m_main_splitter);
    m_right_splitter->setHandleWidth(2);
    m_right_splitter->setChildrenCollapsible(false);
    m_main_splitter->addWidget(m_right_splitter);
    m_main_splitter->setStretchFactor(0, 0);
    m_main_splitter->setStretchFactor(1, 1);

    QWidget *chat_column = new QWidget(m_right_splitter);
    chat_column->setObjectName(QStringLiteral("chatColumn"));
    QVBoxLayout *chat_layout = new QVBoxLayout(chat_column);
    chat_layout->setContentsMargins(0, 0, 0, 0);
    chat_layout->setSpacing(0);

    // 聊天区顶栏：左侧会话栏开关 + 当前会话标题，右侧新建会话与设置入口
    // 解决此前侧栏折叠后界面无可见按钮可展开、设置入口深藏菜单的问题
    QWidget *header = new QWidget(chat_column);
    header->setObjectName(QStringLiteral("chatHeader"));
    header->setAttribute(Qt::WA_StyledBackground, true);
    header->setFixedHeight(48);
    QHBoxLayout *header_layout = new QHBoxLayout(header);
    header_layout->setContentsMargins(12, 0, 12, 0);
    header_layout->setSpacing(8);

    m_sidebar_button = new QToolButton(header);
    m_sidebar_button->setObjectName(QStringLiteral("sidebarToggleButton"));
    m_sidebar_button->setIcon(make_sidebar_icon());
    m_sidebar_button->setIconSize(QSize(16, 16));
    m_sidebar_button->setFixedSize(32, 32);
    m_sidebar_button->setCursor(Qt::PointingHandCursor);
    m_sidebar_button->setToolTip(QStringLiteral("显示 / 隐藏会话列表 (Ctrl+B)"));
    m_sidebar_button->setStyleSheet(QStringLiteral(
        "QToolButton{border:none;border-radius:6px;background:transparent;}"
        "QToolButton:hover{background:#f3f4f6;}"));
    header_layout->addWidget(m_sidebar_button);

    m_header_title = new ElidedLabel(header);
    m_header_title->setStyleSheet(QStringLiteral("color:#1f2328;font-size:14px;font-weight:600;background:transparent;"));
    m_header_title->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_header_title->setMinimumWidth(60);
    m_header_title->set_full_text(QStringLiteral("新对话"));
    header_layout->addWidget(m_header_title, 1);

    // 新建按钮左侧：主题一键切换图标（浅色显示月亮 / 深色显示太阳）
    QToolButton *header_theme_btn = new QToolButton(header);
    header_theme_btn->setObjectName(QStringLiteral("themeToggleButton"));
    header_theme_btn->setIcon(make_theme_toggle_icon(Theme::is_dark()));
    header_theme_btn->setIconSize(QSize(16, 16));
    header_theme_btn->setFixedSize(30, 30);
    header_theme_btn->setCursor(Qt::PointingHandCursor);
    header_theme_btn->setToolTip(Theme::is_dark() ? QStringLiteral("切换浅色主题") : QStringLiteral("切换深色主题"));
    header_theme_btn->setStyleSheet(QStringLiteral(
        "QToolButton{border:none;border-radius:15px;background:transparent;}"
        "QToolButton:hover{background:#f3f4f6;}"));
    connect(header_theme_btn, &QToolButton::clicked, this, [this]() {
        const bool next_dark = !Theme::is_dark();
        m_settings->set_dark_theme(next_dark);
        m_settings->sync();
        Theme::set_dark(next_dark);
    });
    header_layout->addWidget(header_theme_btn);
    connect(Theme::notifier(), &ThemeNotifier::changed, this, [this]() {
        if (m_sidebar_button)
            m_sidebar_button->setIcon(make_sidebar_icon());
        if (QToolButton *btn = findChild<QToolButton *>(QStringLiteral("themeToggleButton"))) {
            btn->setIcon(make_theme_toggle_icon(Theme::is_dark()));
            btn->setToolTip(Theme::is_dark() ? QStringLiteral("切换浅色主题") : QStringLiteral("切换深色主题"));
        }
    });

    QToolButton *header_new_btn = new QToolButton(header);
    header_new_btn->setText(QStringLiteral("＋ 新建"));
    header_new_btn->setToolTip(QStringLiteral("新建会话 (Ctrl+N)"));
    header_new_btn->setCursor(Qt::PointingHandCursor);
    header_new_btn->setFixedHeight(30);
    header_new_btn->setStyleSheet(QStringLiteral(
        "QToolButton{border:1px solid #d0d7de;border-radius:15px;padding:0 12px;background:#ffffff;color:#1f2328;font-size:12px;}"
        "QToolButton:hover{background:#f6f8fa;border-color:#afb8c1;}"));
    connect(header_new_btn, &QToolButton::clicked, this, &MainWindow::on_new_session);
    header_layout->addWidget(header_new_btn);

    QToolButton *header_settings_btn = new QToolButton(header);
    header_settings_btn->setText(QStringLiteral("设置"));
    header_settings_btn->setToolTip(QStringLiteral("打开设置 (Ctrl+,)"));
    header_settings_btn->setCursor(Qt::PointingHandCursor);
    header_settings_btn->setFixedHeight(30);
    header_settings_btn->setStyleSheet(QStringLiteral(
        "QToolButton{border:none;border-radius:15px;padding:0 12px;background:transparent;color:#57606a;font-size:12px;}"
        "QToolButton:hover{background:#f3f4f6;color:#1f2328;}"));
    connect(header_settings_btn, &QToolButton::clicked, this, &MainWindow::on_open_settings);
    header_layout->addWidget(header_settings_btn);
    chat_layout->addWidget(header);

    m_api_banner = new QLabel(chat_column);
    m_api_banner->setObjectName(QStringLiteral("apiBanner"));
    m_api_banner->setText(QStringLiteral("尚未设置 API Key，请点击右上角「设置」完成配置后再开始对话。"));
    m_api_banner->setAlignment(Qt::AlignCenter);
    m_api_banner->setStyleSheet(QStringLiteral(
        "QLabel#apiBanner{background:#fff8e6;color:#9a6700;border-bottom:1px solid #f0d48a;padding:6px 12px;font-size:12px;}"));
    m_api_banner->setVisible(false);
    chat_layout->addWidget(m_api_banner);

    m_message_list = new MessageListWidget(chat_column);
    chat_layout->addWidget(m_message_list, 1);

    m_input = new InputWidget(chat_column);
    chat_layout->addWidget(m_input);

    m_search_panel = new SearchPanel(m_right_splitter);
    m_search_panel->setVisible(false);

    m_right_splitter->addWidget(chat_column);
    m_right_splitter->addWidget(m_search_panel);
    m_right_splitter->setStretchFactor(0, 1);
    m_right_splitter->setStretchFactor(1, 0);
    m_right_splitter->setSizes(QList<int>() << 800 << 320);

    root->addWidget(m_main_splitter);
    setCentralWidget(central);
    m_main_splitter->setSizes(QList<int>() << 240 << 880);

    statusBar()->setSizeGripEnabled(false);
    statusBar()->setFixedHeight(25);
    statusBar()->showMessage(QStringLiteral("就绪"));

    // 会话列表
    connect(m_session_list, &SessionListWidget::new_requested, this, &MainWindow::on_new_session);
    connect(m_session_list, &SessionListWidget::session_selected, this, &MainWindow::on_session_selected);
    connect(m_session_list, &SessionListWidget::rename_requested, this, &MainWindow::on_rename_session);
    connect(m_session_list, &SessionListWidget::delete_requested, this, &MainWindow::on_delete_sessions);
    connect(m_session_list, &SessionListWidget::pin_requested, this, &MainWindow::on_pin_session);

    // 输入区
    connect(m_input, &InputWidget::send_requested, this, &MainWindow::on_send_requested);
    connect(m_input, &InputWidget::stop_requested, this, &MainWindow::on_stop_requested);
    connect(m_input, &InputWidget::files_added, this, &MainWindow::on_files_added);
    connect(m_input, &InputWidget::image_pasted, this, &MainWindow::on_image_pasted);
    connect(m_input, &InputWidget::attachment_remove_requested, this, &MainWindow::on_attachment_remove_requested);
    connect(m_input, &InputWidget::attachment_retry_requested, this, &MainWindow::on_attachment_retry_requested);
    connect(m_input, &InputWidget::thinking_changed, this, &MainWindow::on_thinking_changed);
    connect(m_input, &InputWidget::search_changed, this, &MainWindow::on_search_changed);
    connect(m_input, &InputWidget::model_changed, this, &MainWindow::on_model_changed);
    refresh_model_choices();

    // 消息列表
    connect(m_message_list, &MessageListWidget::retry_requested, this, &MainWindow::on_retry_requested);
    connect(m_message_list, &MessageListWidget::sources_requested, this, &MainWindow::on_sources_requested);
    // 输入框跟随消息内容列的实际左边界与宽度变化，保证上下左右边缘严格对齐
    connect(m_message_list, &MessageListWidget::content_layout_changed, m_input, &InputWidget::set_content_layout);

    // 来源面板
    connect(m_search_panel, &SearchPanel::close_requested, this, &MainWindow::on_search_panel_close);
}

/**
 * @brief       创建菜单与动作
 *
 * @return      none
 * @doxygen_sig_fp cd949fdb4f2e243a
 */
void MainWindow::setup_menu()
{
    QMenu *file_menu = menuBar()->addMenu(QStringLiteral("文件(&F)"));
    QAction *new_act = file_menu->addAction(QStringLiteral("新建会话(&N)"));
    new_act->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
    connect(new_act, &QAction::triggered, this, &MainWindow::on_new_session);
    QAction *settings_act = file_menu->addAction(QStringLiteral("设置(&S)..."));
    settings_act->setShortcut(QKeySequence(QStringLiteral("Ctrl+,")));
    connect(settings_act, &QAction::triggered, this, &MainWindow::on_open_settings);
    file_menu->addSeparator();
    QAction *quit_act = file_menu->addAction(QStringLiteral("退出(&Q)"));
    quit_act->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    connect(quit_act, &QAction::triggered, this, &QWidget::close);

    QMenu *view_menu = menuBar()->addMenu(QStringLiteral("视图(&V)"));
    m_toggle_sessions_action = view_menu->addAction(QStringLiteral("显示会话列表(&B)"));
    m_toggle_sessions_action->setCheckable(true);
    m_toggle_sessions_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+B")));
    m_toggle_sessions_action->setChecked(!m_settings->sider_collapsed());
    connect(m_toggle_sessions_action, &QAction::toggled, this, &MainWindow::on_toggle_sessions);
    // 顶栏侧栏按钮统一转发给同一个 checkable Action，保证菜单勾选、Ctrl+B、顶栏按钮三处状态一致且不重复执行
    connect(m_sidebar_button, &QToolButton::clicked, m_toggle_sessions_action, &QAction::trigger);

    QMenu *help_menu = menuBar()->addMenu(QStringLiteral("帮助(&H)"));
    QAction *online_update_act = help_menu->addAction(QStringLiteral("在线更新(&U)..."));
    connect(online_update_act, &QAction::triggered, this, &MainWindow::on_show_online_update);
    QAction *update_notes_act = help_menu->addAction(QStringLiteral("更新说明(&R)"));
    connect(update_notes_act, &QAction::triggered, this, &MainWindow::on_show_update_notes);
    help_menu->addSeparator();
    QAction *about_act = help_menu->addAction(QStringLiteral("关于(&A)..."));
    connect(about_act, &QAction::triggered, this, &MainWindow::on_show_about);
}

/**
 * @brief       应用窗口的浅色样式表
 *
 * @return      none
 * @doxygen_sig_fp fdbb74e9cca96ac8
 */
void MainWindow::apply_style()
{
    setStyleSheet(QStringLiteral(
        "QMainWindow{background:#ffffff;}"
        "QWidget#centralRoot{background:#ffffff;}"
        "QWidget#chatColumn{background:#ffffff;}"
        "QWidget#chatHeader{background:#ffffff;border-bottom:1px solid #eaeef2;}"
        "QWidget#sessionListPanel{background:#f6f8fa;}"
        "QScrollArea#messageList{background:#ffffff;}"
        "QWidget#messageContainer{background:#ffffff;}"
        "QWidget#assistantFrame{background:transparent;border:none;}"
        "QFrame#userBubble{background:#ddf4ff;border:none;border-radius:12px;}"
        "QMenuBar{background:#ffffff;border-bottom:1px solid #eaeef2;padding:2px 4px;}"
        "QMenuBar::item{background:transparent;padding:4px 10px;border-radius:4px;color:#1f2328;}"
        "QMenuBar::item:selected,QMenuBar::item:pressed{background:#f3f4f6;}"
        "QMenu{background:#ffffff;border:1px solid #d0d7de;border-radius:6px;padding:4px;}"
        "QMenu::item{padding:5px 24px 5px 20px;border-radius:4px;color:#1f2328;}"
        "QMenu::item:selected{background:#ddf4ff;color:#0550ae;}"
        "QMenu::separator{height:1px;background:#eaeef2;margin:4px 8px;}"
        "QSplitter::handle{background:#eaeef2;}"
        "QSplitter::handle:hover{background:#b6e3ff;}"
        "QStatusBar{background:#f6f8fa;color:#57606a;border-top:1px solid #eaeef2;font-size:12px;}"
        "QScrollBar:vertical{background:transparent;width:10px;margin:2px;}"
        "QScrollBar::handle:vertical{background:#d0d7de;border-radius:4px;min-height:24px;}"
        "QScrollBar::handle:vertical:hover{background:#afb8c1;}"
        "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical{height:0;}"
        "QScrollBar:horizontal{background:transparent;height:8px;margin:2px;}"
        "QScrollBar::handle:horizontal{background:#d0d7de;border-radius:3px;min-width:24px;}"
        "QScrollBar::add-line:horizontal,QScrollBar::sub-line:horizontal{width:0;}"));
}

/**
 * @brief       更新窗口标题
 *
 * @return      none
 * @doxygen_sig_fp a1cff80320eed0bd
 */
void MainWindow::update_window_title()
{
    const QString title = m_controller->current_session().title.trimmed();
    if (title.isEmpty())
        setWindowTitle(QString::fromLatin1(APP_FULL_TITLE));
    else
        setWindowTitle(QStringLiteral("%1 - %2").arg(title, QString::fromLatin1(APP_FULL_TITLE)));
    update_header_title();
}

/**
 * @brief       更新聊天顶栏中显示的当前会话标题
 *
 * @return      none
 * @doxygen_sig_fp ef1fb29c74d834ad
 */
void MainWindow::update_header_title()
{
    if (!m_header_title)
        return;
    QString title = m_controller->current_session().title.trimmed();
    if (title.isEmpty())
        title = QStringLiteral("新对话");
    m_header_title->set_full_text(title);
}

/**
 * @brief       刷新 API Key 缺失提示条
 *
 * @return      none
 * @doxygen_sig_fp 5f41d81a64ba067b
 */
void MainWindow::update_api_banner()
{
    const ModelProvider p = m_settings->provider(m_settings->selected_provider_id());
    const bool missing = effective_api_key(p).isEmpty();
    m_api_banner->setVisible(missing);
}

/**
 * @brief       重新加载会话列表
 *
 * @return      none
 * @doxygen_sig_fp 983ae9eb952c3df6
 */
void MainWindow::refresh_sessions()
{
    QVector<SessionMeta> metas = m_store->list_sessions();
    const Session &cur = m_controller->current_session();
    bool found = false;
    for (SessionMeta &meta : metas) {
        if (meta.id == cur.id) {
            meta.title = cur.title;
            meta.updatedAt = cur.updatedAt;
            meta.messageCount = cur.messages.size();
            found = true;
            break;
        }
    }
    if (!found && cur.id != QString()) {
        SessionMeta meta;
        meta.id = cur.id;
        meta.title = cur.title;
        meta.createdAt = cur.createdAt;
        meta.updatedAt = cur.updatedAt;
        meta.messageCount = cur.messages.size();
        metas.prepend(meta);
    }
    std::sort(metas.begin(), metas.end(), [](const SessionMeta &a, const SessionMeta &b) {
        if (a.updatedAt != b.updatedAt)
            return a.updatedAt > b.updatedAt;
        return a.id < b.id;
    });
    m_session_list->set_sessions(metas, cur.id);
}

/**
 * @brief       将指定会话加载到界面
 *
 * @return      none
 * @doxygen_sig_fp b407f28fc60fec20
 */
void MainWindow::load_session_into_ui()
{
    m_message_list->set_messages(m_controller->current_session().messages);
    show_search_panel(false);
    m_search_panel->clear_sources();
    update_window_title();
}

/**
 * @brief       响应控制器新建会话并刷新列表
 *
 * @return      none
 * @doxygen_sig_fp 50eb64a3b6179caf
 */
void MainWindow::on_new_session()
{
    if (m_controller->is_streaming()) {
        statusBar()->showMessage(QStringLiteral("请先停止当前生成"), 4000);
        return;
    }
    m_controller->new_session();
    m_input->focus_input();
}

/**
 * @brief       处理会话列表选择变化
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp 45367dad42b16ccb
 */
void MainWindow::on_session_selected(const QString &id)
{
    if (m_controller->is_streaming()) {
        statusBar()->showMessage(QStringLiteral("请先停止当前生成"), 4000);
        refresh_sessions();
        return;
    }
    if (id == m_controller->current_session_id())
        return;
    m_controller->switch_session(id);
}

/**
 * @brief       响应控制器重命名会话并刷新列表
 *
 * @param[in]   {id} const QString& 对象标识
 * @param[in]   {title} const QString& 会话标题
 * @return      none
 * @doxygen_sig_fp b28068fb59ef2692
 */
void MainWindow::on_rename_session(const QString &id, const QString &title)
{
    m_controller->rename_session(id, title);
}

/**
 * @brief       响应控制器批量删除会话并刷新列表
 *
 * @param[in]   {ids} const QStringList& 会话 ID 列表
 * @return      none
 * @doxygen_sig_fp 7ea8c8061f85e8a9
 */
void MainWindow::on_delete_sessions(const QStringList &ids)
{
    m_controller->delete_sessions(ids);
}

/**
 * @brief       响应会话置顶请求并刷新列表
 *
 * @param[in]   {id} const QString& 对象标识
 * @param[in]   {pinned} bool 是否置顶
 * @return      none
 * @doxygen_sig_fp 4a513770e7220c2a
 */
void MainWindow::on_pin_session(const QString &id, bool pinned)
{
    m_controller->set_session_pinned(id, pinned);
}

/**
 * @brief       信号：请求发送输入内容
 *
 * @param[in]   {text} const QString& 文本内容
 * @param[in]   {attachments} const QVector<llm::MessageAttachment>& 附件列表
 * @param[in]   {thinking} bool 是否开启深度思考
 * @param[in]   {search} bool 是否开启联网搜索
 * @return      none
 * @doxygen_sig_fp c99ab2d4d330e676
 */
void MainWindow::on_send_requested(const QString &text, const QVector<llm::MessageAttachment> &attachments,
                                   bool thinking, bool search)
{
    m_controller->send_message(text, attachments, thinking, search);
    if (m_controller->is_streaming())
        m_input->clear_after_send();
}

/**
 * @brief       信号：请求停止生成
 *
 * @return      none
 * @doxygen_sig_fp d10d24632588406a
 */
void MainWindow::on_stop_requested()
{
    m_controller->stop_generation();
}

/**
 * @brief       信号：请求添加文件
 *
 * @param[in]   {paths} const QStringList& 文件路径列表
 * @return      none
 * @doxygen_sig_fp 8069599a16d3bd39
 */
void MainWindow::on_files_added(const QStringList &paths)
{
    QStringList errors;
    const QVector<llm::MessageAttachment> created =
        m_attachments->add_files(paths, m_input->drafts().size(), &errors);
    for (const auto &att : created)
        m_input->add_attachment(att);
    if (!errors.isEmpty()) {
        statusBar()->showMessage(errors.join(QStringLiteral("；")), 8000);
        QMessageBox::warning(this, QStringLiteral("附件"), errors.join(QLatin1Char('\n')));
    }
}

/**
 * @brief       信号：请求添加粘贴图片
 *
 * @param[in]   {image} const QImage& 图片对象
 * @return      none
 * @doxygen_sig_fp e32e736b102f3c14
 */
void MainWindow::on_image_pasted(const QImage &image)
{
    bool ok = false;
    QString error;
    const llm::MessageAttachment att =
        m_attachments->add_image(image, m_input->drafts().size(), &ok, &error);
    if (!ok) {
        statusBar()->showMessage(error, 6000);
        return;
    }
    m_input->add_attachment(att);
}

/**
 * @brief       信号：请求移除附件
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp 2b244ded360899cc
 */
void MainWindow::on_attachment_remove_requested(const QString &id)
{
    m_attachments->remove_attachment(id);
}

/**
 * @brief       信号：请求重试上传附件
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp 69e962875d57da8a
 */
void MainWindow::on_attachment_retry_requested(const QString &id)
{
    m_attachments->retry_upload(id);
}

/**
 * @brief       刷新单个附件卡片状态
 *
 * @param[in]   {att} const llm::MessageAttachment& 附件对象
 * @return      none
 * @doxygen_sig_fp eebfc14f0c3cb90e
 */
void MainWindow::on_attachment_updated(const llm::MessageAttachment &att)
{
    m_input->update_attachment(att);
}

/**
 * @brief       移除附件卡片
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp d58b91aedb9565b8
 */
void MainWindow::on_attachment_removed(const QString &id)
{
    m_input->remove_attachment_card(id);
}

/**
 * @brief       处理流式状态变化
 *
 * @param[in]   {streaming} bool 是否正在流式生成
 * @return      none
 * @doxygen_sig_fp 36d3bc43975c4ec5
 */
void MainWindow::on_streaming_changed(bool streaming)
{
    m_input->set_sending(streaming);
    if (!streaming)
        m_input->focus_input();
}

/**
 * @brief       响应会话列表变化并刷新界面
 *
 * @return      none
 * @doxygen_sig_fp 5976318f6ec8172c
 */
void MainWindow::on_sessions_changed()
{
    refresh_sessions();
}

/**
 * @brief       响应会话切换并刷新界面
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp d00c66d686d96093
 */
void MainWindow::on_session_switched(const QString &id)
{
    Q_UNUSED(id);
    // 切换会话时清理未发送的草稿附件
    const auto drafts = m_input->drafts();
    for (const auto &d : drafts)
        m_attachments->remove_attachment(d.id);
    m_input->clear_after_send();
    load_session_into_ui();
}

/**
 * @brief       处理会话更新
 *
 * @return      none
 * @doxygen_sig_fp ee9a5501dbb143d8
 */
void MainWindow::on_session_updated()
{
    update_window_title();
    update_api_banner();
    refresh_sessions();
}

/**
 * @brief       向列表添加一条消息控件
 *
 * @param[in]   {index} int 索引
 * @return      none
 * @doxygen_sig_fp b3503d4deb8d3781
 */
void MainWindow::on_message_added(int index)
{
    Q_UNUSED(index);
    m_message_list->set_messages(m_controller->current_session().messages);
}

/**
 * @brief       刷新指定消息控件
 *
 * @param[in]   {index} int 索引
 * @return      none
 * @doxygen_sig_fp a7329c4250597465
 */
void MainWindow::on_message_updated(int index)
{
    const auto &msgs = m_controller->current_session().messages;
    if (index < 0 || index >= msgs.size())
        return;
    m_message_list->schedule_update(index, msgs.at(index));
}

/**
 * @brief       处理标题生成
 *
 * @param[in]   {title} const QString& 会话标题
 * @return      none
 * @doxygen_sig_fp 02c3c0ef62f3b130
 */
void MainWindow::on_title_generated(const QString &title)
{
    Q_UNUSED(title);
    update_window_title();
    refresh_sessions();
}

/**
 * @brief       处理状态消息
 *
 * @param[in]   {text} const QString& 文本内容
 * @return      none
 * @doxygen_sig_fp 7dde1eda201a8a1d
 */
void MainWindow::on_status_message(const QString &text)
{
    statusBar()->showMessage(text, 6000);
}

/**
 * @brief       处理错误状态
 *
 * @param[in]   {text} const QString& 文本内容
 * @return      none
 * @doxygen_sig_fp 9282782b34857c95
 */
void MainWindow::on_error_status(const QString &text)
{
    statusBar()->showMessage(text, 12000);
}

/**
 * @brief       信号：请求重试指定助手消息
 *
 * @param[in]   {index} int 助手消息在会话消息列表中的下标
 * @return      none
 * @doxygen_sig_fp 63ebc6501b913a1d
 */
void MainWindow::on_retry_requested(int index)
{
    m_controller->retry_message(index);
}

/**
 * @brief       信号：请求展示来源抽屉
 *
 * @param[in]   {index} int 索引
 * @param[in]   {sources} const QVector<llm::SourceItem>& 来源列表
 * @return      none
 * @doxygen_sig_fp e4ac28fba7cc2ed7
 */
void MainWindow::on_sources_requested(int index, const QVector<llm::SourceItem> &sources)
{
    Q_UNUSED(index);
    if (sources.isEmpty())
        return;
    m_search_panel->set_sources(sources);
    show_search_panel(true);
}

/**
 * @brief       关闭来源抽屉
 *
 * @return      none
 * @doxygen_sig_fp 2438faca912bcebc
 */
void MainWindow::on_search_panel_close()
{
    show_search_panel(false);
}

/**
 * @brief       显示来源抽屉并填充来源
 *
 * @param[in]   {show} bool 是否显示
 * @return      none
 * @doxygen_sig_fp d147f65796d7d0f0
 */
void MainWindow::show_search_panel(bool show)
{
    m_search_panel->setVisible(show);
    if (show) {
        QList<int> sizes = m_right_splitter->sizes();
        if (sizes.size() == 2) {
            const int total = sizes.at(0) + sizes.at(1);
            sizes[0] = qMax(400, total - 340);
            sizes[1] = total - sizes.at(0);
            m_right_splitter->setSizes(sizes);
        }
    }
}

/**
 * @brief       打开设置对话框
 *
 * @return      none
 * @doxygen_sig_fp 6b4041a0430720bf
 */
void MainWindow::on_open_settings()
{
    SettingsDialog dlg(m_settings, m_store, m_controller->is_streaming(), !m_input->drafts().isEmpty(), this);
    connect(&dlg, &SettingsDialog::history_imported, this, &MainWindow::on_history_imported);
    connect(&dlg, &SettingsDialog::providers_changed, this, &MainWindow::on_providers_changed);
    if (dlg.exec() == QDialog::Accepted) {
        if (dlg.restart_requested()) {
            restart_application();
            return;
        }
        // 设置页切换主题时在当前进程内立即生效，无需重启应用
        if (Theme::is_dark() != m_settings->dark_theme())
            Theme::set_dark(m_settings->dark_theme());
        m_input->set_thinking_checked(m_settings->thinking_default());
        m_input->set_search_checked(m_settings->search_default());
        update_api_banner();
        statusBar()->showMessage(QStringLiteral("设置已保存"), 4000);
    }
}

/**
 * @brief       启动新进程并退出当前应用（用于数据目录迁移后生效）
 *
 * @return      none
 * @doxygen_sig_fp 5f5045bbdf4482d2
 */
void MainWindow::restart_application()
{
    // EVB 临时映射路径下启动的新进程不可靠：提示用户手动重启，保留当前窗口不退出
    if (!UpdateApplier::check_exe_path_trusted()) {
        QMessageBox::warning(this, QStringLiteral("重启应用"),
                             QStringLiteral("数据目录已更改，但当前程序位于临时运行目录，无法自动重启。\n请手动关闭并重新打开应用以使用新目录。"));
        return;
    }
    const QString exe = UpdateApplier::get_exe_path();
    const QString dir = UpdateApplier::get_exe_dir();
    if (!QProcess::startDetached(exe, QStringList(), dir)) {
        QMessageBox::warning(this, QStringLiteral("重启应用"),
                             QStringLiteral("数据目录已更改，但自动重启失败。\n请手动关闭并重新打开应用以使用新目录。"));
    }
    close();
    // 主窗口关闭后若还有非模态窗口（如更新说明）会阻止事件循环退出，这里显式退出当前进程
    QTimer::singleShot(300, qApp, &QApplication::quit);
}

/**
 * @brief       响应模型选择器的切换，保存为当前模型
 *
 * @param[in]   {providerId} const QString& 提供商 ID
 * @param[in]   {model} const QString& 模型 ID
 * @return      none
 * @doxygen_sig_fp 8b1498c14e52a8cc
 */
void MainWindow::on_model_changed(const QString &providerId, const QString &model)
{
    m_settings->set_selected_model(providerId, model);
    const ModelProvider selected = m_settings->provider(providerId);
    const bool deepseek = selected.id == QLatin1String("deepseek") || selected.protocol == QLatin1String(protocol::kDeepSeek);
    const bool extended = deepseek && DeepSeekAdapter::supports_deepseek_extensions(model);
    m_input->set_deepseek_options_enabled(deepseek, extended);
    // 非 DeepSeek 协议图片随请求 base64 内联发送：草稿附件不走上行上传，输入区改为就绪态
    m_attachments->set_inline_mode(!deepseek);
    m_input->set_inline_attachments(!deepseek);
    update_api_banner();
}

/**
 * @brief       提供商列表变化后刷新模型选择器与横幅
 *
 * @return      none
 * @doxygen_sig_fp f58c825d077d2cbc
 */
void MainWindow::on_providers_changed()
{
    refresh_model_choices();
    update_api_banner();
}

/**
 * @brief       历史对话导入成功后重载会话列表与当前会话
 *
 * @return      none
 * @doxygen_sig_fp bb9828943111c2d2
 */
void MainWindow::on_history_imported()
{
    // 导入替换了全部会话：load_initial 按上次会话或最新会话重新加载，并通过信号刷新列表与消息区
    m_controller->load_initial();
}

/**
 * @brief       按当前设置刷新模型选择器
 *
 * @return      none
 * @doxygen_sig_fp d7c4ea53a23791aa
 */
void MainWindow::refresh_model_choices()
{
    m_input->set_model_choices(m_settings->providers(), m_settings->selected_provider_id(),
                               m_settings->selected_model());
    const ModelProvider selected = m_settings->provider(m_settings->selected_provider_id());
    const bool deepseek = selected.id == QLatin1String("deepseek") || selected.protocol == QLatin1String(protocol::kDeepSeek);
    const bool extended = deepseek && DeepSeekAdapter::supports_deepseek_extensions(m_settings->selected_model());
    m_input->set_deepseek_options_enabled(deepseek, extended);
    m_attachments->set_inline_mode(!deepseek);
    m_input->set_inline_attachments(!deepseek);
}

/**
 * @brief       打开关于对话框
 *
 * @return      none
 * @doxygen_sig_fp b128261e5d3c99d8
 */
void MainWindow::on_show_about()
{
    AboutDialog dlg(this);
    dlg.exec();
}

/**
 * @brief       打开在线更新窗口（模态）
 *
 * @return      none
 * @details     传入「对话是否正在流式生成」的回调：生成过程中启动新版本会中断回答，
 *              因此下载与切换版本前先由窗口向该回调确认
 * @doxygen_sig_fp 65ceec48d095d07f
 */
void MainWindow::on_show_online_update()
{
    OnlineUpdateDialog dlg([this]() { return m_controller && m_controller->is_streaming(); }, this);
    dlg.exec();
}

/**
 * @brief       非模态打开「更新说明」窗口
 *
 * @return      none
 * @details     窗口挂在本窗口下并 WA_DeleteOnClose，关闭即销毁；
 *              已打开过则直接前置，避免同一时刻弹出多个相同窗口
 * @doxygen_sig_fp 3e4cbdef4589958d
 */
void MainWindow::on_show_update_notes()
{
    // 已打开则前置已有窗口，避免重复弹出
    if (m_updateNotesWnd) {
        m_updateNotesWnd->show();
        m_updateNotesWnd->raise();
        m_updateNotesWnd->activateWindow();
        return;
    }

    // 非模态独立窗口：弹出后主窗口仍可正常操作
    m_updateNotesWnd = new UpdateNotesDialog(this);
    m_updateNotesWnd->setAttribute(Qt::WA_DeleteOnClose);
    // 关闭时清空指针，下次点击可重新创建
    connect(m_updateNotesWnd, &QObject::destroyed, this, [this]() {
        m_updateNotesWnd = nullptr;
    });
    m_updateNotesWnd->show();
    m_updateNotesWnd->raise();
    m_updateNotesWnd->activateWindow();
}

/**
 * @brief       切换左侧会话栏显示状态
 *
 * @param[in]   {checked} bool 是否勾选
 * @return      none
 * @doxygen_sig_fp 93bbd863a3d2eb85
 */
void MainWindow::on_toggle_sessions(bool checked)
{
    m_session_list->setVisible(checked);
    m_settings->set_sider_collapsed(!checked);
    // 折叠状态下保存的 splitter 尺寸可能把侧栏宽度记为 0，重新展开时若宽度过小则兜底恢复默认宽度 240
    if (checked && m_session_list->width() < 200) {
        const int total = m_main_splitter->width();
        m_main_splitter->setSizes(QList<int>() << 240 << qMax(0, total - 240));
    }
}

/**
 * @brief       响应深度思考开关变化
 *
 * @param[in]   {checked} bool 是否勾选
 * @return      none
 * @doxygen_sig_fp a1e54a9560053088
 */
void MainWindow::on_thinking_changed(bool checked)
{
    Q_UNUSED(checked);
}

/**
 * @brief       响应联网搜索开关变化
 *
 * @param[in]   {checked} bool 是否勾选
 * @return      none
 * @doxygen_sig_fp a1bb11e425f210ec
 */
void MainWindow::on_search_changed(bool checked)
{
    Q_UNUSED(checked);
}

/**
 * @brief       处理窗口关闭事件
 *
 * @param[in]   {event} QCloseEvent* 事件对象
 * @return      none
 * @doxygen_sig_fp 60adf201c06b52f6
 */
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_controller->is_streaming())
        m_controller->stop_generation();
    m_settings->set_window_geometry(saveGeometry());
    m_settings->set_window_state(m_main_splitter->saveState());
    m_settings->sync();
    event->accept();
}