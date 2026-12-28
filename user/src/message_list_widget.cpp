/**
 * @file        message_list_widget.cpp
 * @brief       消息列表控件实现：居中列、合并刷新、自动滚动与右侧问题导航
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
 * <tr><td>20261224    <td>1.1       <td>lch       <td>消息内容居中，增加右侧问题导航
 * </table>
 */
#include "message_list_widget.h"

#include "message_nav_bar.h"

#include <QElapsedTimer>
#include <QEvent>
#include <QHBoxLayout>
#include <QScrollBar>
#include <QTimer>

namespace {

constexpr int kColumnMaxWidth = 800;   // 消息内容列宽上限（输入框同步同一宽度，保证左右边缘严格对齐）
constexpr int kOuterMinMargin = 20;    // 宽屏居中时的最小左右留白，窄屏时左侧也保持该留白
constexpr int kNavRightReserve = 40;   // 窄屏时右侧预留空间（28px 导航刻度条 + 12px 间距），防止刻度压字
constexpr int kHighlightOffset = 40;   // 滚动到问题顶部以下该距离内视为当前问题
constexpr int kJumpGap = 18;           // 跳转后问题与视口顶部的间距
constexpr int kBuildSliceMs = 12;      // 分批构建每轮最长耗时（毫秒），超过则让出事件循环

/**
 * @brief       生成导航条中问题的展示文本
 *
 * @param[in]   {message} const llm::Message& 用户消息
 * @return      字符串结果
 * @doxygen_sig_fp 35d75e007682ef2a
 */
QString nav_title(const llm::Message &message)
{
    const QString text = message.text.simplified();
    if (!text.isEmpty())
        return text;
    if (!message.attachments.isEmpty())
        return message.attachments.first().name;
    return QStringLiteral("（无内容）");
}

} // namespace

/**
 * @brief       构造消息列表控件
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp b22ec8789a7bc988
 */
MessageListWidget::MessageListWidget(QWidget *parent)
    : QScrollArea(parent)
{
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setObjectName(QStringLiteral("messageList"));

    // 外层两侧弹性留白，中间为列宽受限的消息列
    m_container = new QWidget(this);
    m_container->setObjectName(QStringLiteral("messageContainer"));
    // 外层负责上下边距与居中弹性留白，列内边距保持为 0，使 m_column 宽度即为实际内容宽度
    m_outer_layout = new QHBoxLayout(m_container);
    m_outer_layout->setContentsMargins(kOuterMinMargin, 18, kNavRightReserve, 18);
    m_outer_layout->setSpacing(0);
    m_outer_layout->addStretch(1);

    m_column = new QWidget(m_container);
    m_column->setObjectName(QStringLiteral("messageColumn"));
    m_column->setMaximumWidth(kColumnMaxWidth);
    m_outer_layout->addWidget(m_column, 100);
    m_outer_layout->addStretch(1);

    m_layout = new QVBoxLayout(m_column);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(22);

    m_empty_label = new QLabel(QStringLiteral("开始新的对话\n在下方输入问题，或添加图片/文件附件"), m_column);
    m_empty_label->setAlignment(Qt::AlignCenter);
    m_empty_label->setStyleSheet(QStringLiteral("color:#8c959f;font-size:14px;"));
    m_layout->addWidget(m_empty_label);
    m_layout->addStretch(1);

    setWidget(m_container);

    m_nav = new MessageNavBar(viewport());
    viewport()->installEventFilter(this);
    m_column->installEventFilter(this);
    update_outer_margins();
    connect(m_nav, &MessageNavBar::jump_requested, this, &MessageListWidget::scroll_to_user_message);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &MessageListWidget::update_nav_current);

    // 进入会话时内容高度分多轮布局才稳定：范围变化期间继续贴底，用户主动滚动则取消
    connect(verticalScrollBar(), &QScrollBar::rangeChanged, this, [this](int, int max) {
        if (!m_scroll_bottom_pending)
            return;
        verticalScrollBar()->setValue(max);
        m_bottom_timer.start();
    });
    connect(verticalScrollBar(), &QScrollBar::sliderPressed, this, [this]() { m_scroll_bottom_pending = false; });
    connect(verticalScrollBar(), &QScrollBar::actionTriggered, this, [this](int) { m_scroll_bottom_pending = false; });
    m_bottom_timer.setSingleShot(true);
    m_bottom_timer.setInterval(2000);
    connect(&m_bottom_timer, &QTimer::timeout, this, [this]() {
        // 分批构建尚未结束时保持贴底，避免构建耗时较长时提前失效
        if (m_build_next > 0 || m_build_timer.isActive())
            return;
        m_scroll_bottom_pending = false;
    });

    m_flush_timer.setSingleShot(true);
    m_flush_timer.setInterval(50);
    connect(&m_flush_timer, &QTimer::timeout, this, &MessageListWidget::on_flush_timeout);

    m_build_timer.setSingleShot(true);
    m_build_timer.setInterval(0);
    connect(&m_build_timer, &QTimer::timeout, this, &MessageListWidget::build_batch);
}

/**
 * @brief       判断视图是否接近底部
 *
 * @return      判断结果
 * @doxygen_sig_fp f2fedbfc9a515bb2
 */
bool MessageListWidget::is_near_bottom() const
{
    QScrollBar *bar = verticalScrollBar();
    if (!bar)
        return true;
    return bar->value() >= bar->maximum() - 80;
}

/**
 * @brief       滚动到底部，并在布局稳定前持续保持底部
 *
 * @return      none
 * @doxygen_sig_fp a1597913e171ef96
 */
void MessageListWidget::scroll_to_bottom()
{
    ++m_scroll_generation;
    m_scroll_bottom_pending = true;
    if (QScrollBar *bar = verticalScrollBar())
        bar->setValue(bar->maximum());
    m_bottom_timer.start();
}

/**
 * @brief       构建完成后持续对齐到底部，直到布局稳定或用户主动滚动
 *
 * @return      none
 * @doxygen_sig_fp 4c7d531171486efe
 */
void MessageListWidget::settle_scroll_to_bottom()
{
    scroll_to_bottom();
    const int generation = m_scroll_generation;
    // 控件高度与文档布局会在后续事件循环中继续调整，多轮重新对齐避免停在顶部
    const int delays[] = {0, 60, 150, 300, 600, 1000, 1500};
    for (int delay : delays) {
        QTimer::singleShot(delay, this, [this, generation]() {
            if (generation != m_scroll_generation || !m_scroll_bottom_pending)
                return;
            if (QScrollBar *bar = verticalScrollBar())
                bar->setValue(bar->maximum());
        });
    }
}

/**
 * @brief       刷新空会话提示
 *
 * @return      none
 * @doxygen_sig_fp 7214dc8d1306d79f
 */
void MessageListWidget::update_empty_state()
{
    if (m_empty_label)
        m_empty_label->setVisible(m_widgets.isEmpty());
}

/**
 * @brief       设置消息列表数据
 *
 * @param[in]   {messages} const QVector<llm::Message>& 消息数组
 * @return      none
 * @doxygen_sig_fp 8f53dbb5485b20f9
 */
void MessageListWidget::set_messages(const QVector<llm::Message> &messages)
{
    // 增量复用条件：上一轮消息已全部构建完成，且新列表的前 oldCount 项 ID 与已渲染 ID 完全一致
    // （纯尾部追加，如发送时连续追加 user+assistant 两条）。切换会话、删除、中间插入都会破坏前缀而全量重建。
    bool can_append = (m_build_next == 0 && !m_build_timer.isActive()
                       && !m_rendered_ids.isEmpty() && m_widgets.size() == m_rendered_ids.size()
                       && messages.size() > m_rendered_ids.size());
    if (can_append) {
        for (int i = 0; i < m_rendered_ids.size(); ++i) {
            if (messages.at(i).id != m_rendered_ids.at(i)
                || m_widgets.at(i)->message().id != m_rendered_ids.at(i)) {
                can_append = false;
                break;
            }
        }
    }

    if (can_append) {
        flush_updates();   // 先应用队列中未落盘的流式更新，避免与复用刷新冲突
        const int old_count = m_rendered_ids.size();
        for (int i = 0; i < old_count; ++i)
            m_widgets.at(i)->set_index(i);
        // 刷新最后一条已有消息（可能刚完成上一轮收尾），内容未变时 MessageWidget 内部会跳过
        m_widgets.last()->set_message(messages.at(old_count - 1));

        // 布局末尾是 stretch，新控件依次插到 stretch 前即可保持顺序
        for (int i = old_count; i < messages.size(); ++i) {
            MessageWidget *w = new MessageWidget(m_column);
            w->set_index(i);
            w->set_message(messages.at(i));
            connect(w, &MessageWidget::retry_requested, this, &MessageListWidget::retry_requested);
            connect(w, &MessageWidget::sources_requested, this, &MessageListWidget::sources_requested);
            m_layout->insertWidget(m_layout->count() - 1, w);
            w->show();
            m_widgets.append(w);
        }
        m_rendered_ids.clear();
        for (const llm::Message &msg : messages)
            m_rendered_ids.append(msg.id);
        rebuild_nav();
        update_empty_state();
        if (is_near_bottom() || m_scroll_bottom_pending)
            scroll_to_bottom();
        return;
    }

    m_pending.clear();
    m_flush_timer.stop();
    m_build_timer.stop();
    m_rendered_ids.clear();
    for (const llm::Message &msg : messages)
        m_rendered_ids.append(msg.id);
    m_user_slots.clear();
    m_nav->set_titles(QStringList());
    for (MessageWidget *w : m_widgets) {
        m_layout->removeWidget(w);
        w->hide();
        w->deleteLater();
    }
    m_widgets.clear();

    // 从末尾开始构建：先贴底显示最新消息，之后分批向上补齐更早的消息
    m_build_source = messages;
    m_build_next = messages.size();
    scroll_to_bottom();
    build_batch();
}

/**
 * @brief       分时构建一批消息控件，未完成时让出事件循环，完成后刷新导航并贴底
 *
 * @return      none
 * @doxygen_sig_fp d7b26dd58f2dec0f
 */
void MessageListWidget::build_batch()
{
    QScrollBar *bar = verticalScrollBar();
    const int old_max = bar->maximum();
    const int old_value = bar->value();
    // 本轮的布局与滚动调整完成前不重绘，避免中间状态被画出来造成抖动
    viewport()->setUpdatesEnabled(false);

    QElapsedTimer slice;
    slice.start();
    // 布局中第 0 项是空会话提示标签，消息控件从第 1 项起按顺序排列
    while (m_build_next > 0 && slice.elapsed() < kBuildSliceMs) {
        const int i = m_build_next - 1;
        MessageWidget *w = new MessageWidget(m_column);
        w->set_index(i);
        w->set_message(m_build_source.at(i));
        connect(w, &MessageWidget::retry_requested, this, &MessageListWidget::retry_requested);
        connect(w, &MessageWidget::sources_requested, this, &MessageListWidget::sources_requested);
        m_layout->insertWidget(1, w);
        // QLayout 会以队列方式延迟显示新控件，导致其尺寸在下一轮才生效；这里立即显示，保证本轮布局同步完成
        w->show();
        m_widgets.prepend(w);
        m_build_next = i;
    }
    // 让本轮新增控件的几何尺寸立即生效，再调整滚动位置
    m_container->layout()->activate();
    if (m_scroll_bottom_pending)
        bar->setValue(bar->maximum());
    else
        bar->setValue(old_value + (bar->maximum() - old_max));   // 上方新增内容时保持当前视口内容不动
    viewport()->setUpdatesEnabled(true);

    if (m_build_next > 0) {
        m_build_timer.start();   // 让出事件循环，下一轮继续向上补齐
        return;
    }
    m_build_source.clear();
    rebuild_nav();
    update_empty_state();
    settle_scroll_to_bottom();
}

/**
 * @brief       安排一次合并界面刷新
 *
 * @param[in]   {index} int 索引
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      none
 * @doxygen_sig_fp d339286f5303b19f
 */
void MessageListWidget::schedule_update(int index, const llm::Message &message)
{
    if (index < 0)
        return;
    // 同步更新构建快照，保证尚未构建的消息在后续创建时拿到最新内容
    if (index < m_build_source.size())
        m_build_source[index] = message;
    m_pending.insert(index, message);
    if (!m_flush_timer.isActive())
        m_flush_timer.start();
}

/**
 * @brief       立即刷新所有待更新消息
 *
 * @return      none
 * @doxygen_sig_fp 1316acf18d7901fd
 */
void MessageListWidget::flush_updates()
{
    m_flush_timer.stop();
    if (m_pending.isEmpty())
        return;
    const bool stick = m_scroll_bottom_pending || is_near_bottom();
    for (auto it = m_pending.constBegin(); it != m_pending.constEnd(); ++it) {
        const int idx = it.key();
        // m_widgets 只覆盖已构建的后缀 [m_build_next, 末尾)，需要换算成列表内下标
        const int pos = idx - m_build_next;
        if (pos >= 0 && pos < m_widgets.size())
            m_widgets.at(pos)->set_message(it.value());
    }
    m_pending.clear();
    if (stick)
        scroll_to_bottom();
    update_nav_current();
}

/**
 * @brief       合并刷新流式消息界面
 *
 * @return      none
 * @doxygen_sig_fp c143f2e9b346d264
 */
void MessageListWidget::on_flush_timeout()
{
    flush_updates();
}

/**
 * @brief       视口尺寸变化时摆放右侧导航条
 *
 * @param[in]   {watched} QObject* 监听对象
 * @param[in]   {event} QEvent* 事件
 * @return      是否已处理
 * @doxygen_sig_fp d61eff9abdf370a8
 */
bool MessageListWidget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == viewport()) {
        if (event->type() == QEvent::Resize) {
            const QSize size = viewport()->size();
            m_nav->setGeometry(size.width() - MessageNavBar::kBarWidth, 0, MessageNavBar::kBarWidth, size.height());
            // 视口变宽或变窄时先重算外边距，再同步一次内容列几何（布局触发的 Move/Resize 也会走下方分支去重）
            update_outer_margins();
            emit_content_layout();
        } else if (event->type() == QEvent::Wheel) {
            // 用户主动滚动滚轮时不再强制贴底
            m_scroll_bottom_pending = false;
        }
    } else if (watched == m_column) {
        // 列宽或左右弹性留白变化后立即通知输入区跟随，拖动分隔条时两边同步移动不滞后
        if (event->type() == QEvent::Resize || event->type() == QEvent::Move)
            emit_content_layout();
    }
    return QScrollArea::eventFilter(watched, event);
}

/**
 * @brief       按视口宽度更新消息列外层左右留白
 *
 * @return      none
 * @doxygen_sig_fp d1f3447f2ef1cccf
 */
void MessageListWidget::update_outer_margins()
{
    const int vw = viewport()->width();
    // 视口足够宽时两侧对称留白、由 stretch 居中；窄窗口时左侧 20、右侧 40（右侧给问题导航刻度条让位）
    const int right = (vw - kColumnMaxWidth >= 2 * kNavRightReserve) ? kOuterMinMargin : kNavRightReserve;
    const QMargins target(kOuterMinMargin, 18, right, 18);
    if (m_outer_layout->contentsMargins() != target)
        m_outer_layout->setContentsMargins(target);
}

/**
 * @brief       消息列几何变化时向外发出最新的左边界与宽度
 *
 * @return      none
 * @doxygen_sig_fp 2ff041f3152e4a8b
 */
void MessageListWidget::emit_content_layout()
{
    const int left = m_column->geometry().x();
    const int w = m_column->width();
    if (w <= 0 || (left == m_last_emit_left && w == m_last_emit_width))
        return;
    m_last_emit_left = left;
    m_last_emit_width = w;
    emit content_layout_changed(left, w);
}

/**
 * @brief       按用户消息重建右侧导航条
 *
 * @return      none
 * @doxygen_sig_fp ea25f871a6d8c23c
 */
void MessageListWidget::rebuild_nav()
{
    m_user_slots.clear();
    QStringList titles;
    for (int i = 0; i < m_widgets.size(); ++i) {
        const llm::Message &message = m_widgets.at(i)->message();
        if (message.role != QLatin1String("user"))
            continue;
        m_user_slots.append(i);
        titles << nav_title(message);
    }
    m_nav->set_titles(titles);
    update_nav_current();
}

/**
 * @brief       按当前滚动位置刷新导航高亮
 *
 * @return      none
 * @doxygen_sig_fp e9fe41feeda702b8
 */
void MessageListWidget::update_nav_current()
{
    if (m_user_slots.isEmpty())
        return;
    const int top = verticalScrollBar()->value() + kHighlightOffset;
    int current = 0;
    for (int k = 0; k < m_user_slots.size(); ++k) {
        const int y = m_widgets.at(m_user_slots.at(k))->mapTo(m_container, QPoint(0, 0)).y();
        if (y > top)
            break;
        current = k;
    }
    m_nav->set_current(current);
}

/**
 * @brief       滚动到导航条中第 nav_index 个用户问题
 *
 * @param[in]   {nav_index} int 导航条下标
 * @return      none
 * @doxygen_sig_fp 4d2791f29a3e54d0
 */
void MessageListWidget::scroll_to_user_message(int nav_index)
{
    if (nav_index < 0 || nav_index >= m_user_slots.size())
        return;
    // 主动跳转时取消贴底，否则后续布局变化会把视图拉回底部
    m_scroll_bottom_pending = false;
    const QPoint pos = m_widgets.at(m_user_slots.at(nav_index))->mapTo(m_container, QPoint(0, 0));
    verticalScrollBar()->setValue(pos.y() - kJumpGap);
}
