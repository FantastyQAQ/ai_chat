/**
 * @file        message_nav_bar.cpp
 * @brief       消息导航控件实现：刻度绘制、悬停列表与点击跳转
 * @author      lch
 * @version     1.0
 * @date        20261224
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261224    <td>1.0       <td>lch       <td>创建
 * </table>
 */
#include "message_nav_bar.h"

#include "theme.h"

#include <QEnterEvent>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>

namespace {

constexpr int kEdge = 24;        // 刻度区域上下留白
constexpr int kTickStep = 14;    // 刻度间距上限
constexpr int kTickWidth = 12;
constexpr int kTickHeight = 2;
constexpr int kPopupWidth = 240;
constexpr int kRowHeight = 32;
constexpr int kHideDelay = 150;  // 离开后延迟隐藏，便于移入列表

} // namespace

/**
 * @brief       构造导航控件
 *
 * @param[in]   {parent} QWidget* 父对象（消息列表视口）
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp e762480db184782b
 */
MessageNavBar::MessageNavBar(QWidget *parent)
    : QWidget(parent)
{
    m_popup = new QListWidget(parent);
    m_popup->setObjectName(QStringLiteral("navPopup"));
    m_popup->setFocusPolicy(Qt::NoFocus);
    m_popup->setUniformItemSizes(true);
    m_popup->setStyleSheet(QStringLiteral(
        "QListWidget#navPopup{background:#ffffff;border:1px solid #d0d7de;border-radius:8px;"
        "color:#57606a;font-size:13px;outline:none;}"
        "QListWidget#navPopup::item{padding:0 12px;border-radius:6px;}"
        "QListWidget#navPopup::item:hover{background:#f6f8fa;}"
        "QListWidget#navPopup::item:selected{background:transparent;color:#0969da;}"));
    m_popup->hide();
    m_popup->installEventFilter(this);
    connect(m_popup, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        m_popup->hide();
        emit jump_requested(m_popup->row(item));
    });

    m_hide_timer.setSingleShot(true);
    m_hide_timer.setInterval(kHideDelay);
    connect(&m_hide_timer, &QTimer::timeout, m_popup, &QWidget::hide);
    connect(Theme::notifier(), &ThemeNotifier::changed, this, [this]() { update(); });

    hide();
}

/**
 * @brief       设置问题列表
 *
 * @param[in]   {titles} const QStringList& 每个用户问题的展示文本
 * @return      none
 * @doxygen_sig_fp 2b4b989859d9b347
 */
void MessageNavBar::set_titles(const QStringList &titles)
{
    m_titles = titles;
    m_current = -1;
    m_popup->clear();
    for (const QString &title : titles) {
        QListWidgetItem *item = new QListWidgetItem(title, m_popup);
        item->setSizeHint(QSize(0, kRowHeight));
    }
    if (m_titles.isEmpty())
        m_popup->hide();
    setVisible(!m_titles.isEmpty());
    update();
}

/**
 * @brief       设置当前高亮的问题
 *
 * @param[in]   {index} int 问题下标，-1 表示无高亮
 * @return      none
 * @doxygen_sig_fp 0c8bf30a55287dab
 */
void MessageNavBar::set_current(int index)
{
    m_current = index;
    m_popup->setCurrentRow(index);
    update();
}

/**
 * @brief       绘制刻度
 *
 * @param[in]   {event} QPaintEvent* 绘制事件
 * @return      none
 * @doxygen_sig_fp e8d1089e6627a3d5
 */
void MessageNavBar::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const int x = (width() - kTickWidth) / 2;
    for (int i = 0; i < m_titles.size(); ++i) {
        painter.setBrush(i == m_current ? Theme::color(QStringLiteral("#0969da")) : Theme::color(QStringLiteral("#afb8c1")));
        painter.drawRoundedRect(QRect(x, get_tick_y(i) - kTickHeight / 2, kTickWidth, kTickHeight), 1, 1);
    }
}

/**
 * @brief       处理点击，跳转到最近的刻度
 *
 * @param[in]   {event} QMouseEvent* 鼠标事件
 * @return      none
 * @doxygen_sig_fp 0444c727033608c6
 */
void MessageNavBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !m_titles.isEmpty()) {
        m_popup->hide();
        emit jump_requested(get_nearest_tick(event->position().toPoint().y()));
    }
    QWidget::mouseReleaseEvent(event);
}

/**
 * @brief       鼠标进入时显示问题列表
 *
 * @param[in]   {event} QEnterEvent* 进入事件
 * @return      none
 * @doxygen_sig_fp 903bee70948ca89d
 */
void MessageNavBar::enterEvent(QEnterEvent *event)
{
    m_hide_timer.stop();
    show_popup();
    QWidget::enterEvent(event);
}

/**
 * @brief       鼠标离开时延迟隐藏问题列表
 *
 * @param[in]   {event} QEvent* 离开事件
 * @return      none
 * @doxygen_sig_fp 8881a4b1e6c8dc44
 */
void MessageNavBar::leaveEvent(QEvent *event)
{
    m_hide_timer.start();
    QWidget::leaveEvent(event);
}

/**
 * @brief       监听问题列表的进入与离开，避免移入列表时被隐藏
 *
 * @param[in]   {watched} QObject* 监听对象
 * @param[in]   {event} QEvent* 事件
 * @return      是否已处理
 * @doxygen_sig_fp 6a8136776aede9af
 */
bool MessageNavBar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_popup) {
        if (event->type() == QEvent::Enter)
            m_hide_timer.stop();
        else if (event->type() == QEvent::Leave)
            m_hide_timer.start();
    }
    return QWidget::eventFilter(watched, event);
}

/**
 * @brief       获取刻度间距
 *
 * @return      间距（像素）
 * @doxygen_sig_fp 1f64b4c7dd0605b4
 */
int MessageNavBar::get_tick_step() const
{
    const int count = qMax(1, static_cast<int>(m_titles.size()));
    return qBound(3, (height() - 2 * kEdge) / count, kTickStep);
}

/**
 * @brief       获取指定刻度的纵坐标
 *
 * @param[in]   {index} int 刻度下标
 * @return      纵坐标
 * @doxygen_sig_fp dff5504fdfac7c88
 */
int MessageNavBar::get_tick_y(int index) const
{
    const int step = get_tick_step();
    const int total = (static_cast<int>(m_titles.size()) - 1) * step;
    const int first = qMax(kEdge, (height() - total) / 2);
    return first + index * step;
}

/**
 * @brief       获取离纵坐标最近的刻度下标
 *
 * @param[in]   {y} int 纵坐标
 * @return      刻度下标
 * @doxygen_sig_fp 46a8c0187beaea95
 */
int MessageNavBar::get_nearest_tick(int y) const
{
    const int step = get_tick_step();
    const int offset = qRound((y - get_tick_y(0)) / static_cast<double>(step));
    return qBound(0, offset, static_cast<int>(m_titles.size()) - 1);
}

/**
 * @brief       显示问题列表并定位到导航条左侧
 *
 * @return      none
 * @doxygen_sig_fp aa10db05584ef97b
 */
void MessageNavBar::show_popup()
{
    if (m_titles.isEmpty())
        return;
    const int area_height = parentWidget()->height();
    const int height = qMin(static_cast<int>(m_titles.size()) * kRowHeight + 2, area_height - 2 * kEdge);
    const QRect bar = geometry();
    const int top = qBound(kEdge, bar.center().y() - height / 2, area_height - height - kEdge);
    m_popup->setGeometry(bar.x() - kPopupWidth, top, kPopupWidth, height);
    m_popup->show();
    m_popup->raise();
    if (m_current >= 0)
        m_popup->scrollToItem(m_popup->item(m_current));
}
