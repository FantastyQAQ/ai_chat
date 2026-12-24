/**
 * @file        session_list_widget.cpp
 * @brief       左侧会话列表控件实现：右键菜单、置顶图标与多选批量删除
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
 * <tr><td>20261224    <td>1.1       <td>lch       <td>增加右键菜单（置顶、重命名、删除）与多选批量删除
 * </table>
 */
#include "session_list_widget.h"

#include <QAction>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPolygonF>
#include <QVBoxLayout>

namespace {

constexpr int kPinnedRole = Qt::UserRole + 1;   // 列表项是否置顶
constexpr int kIconSize = 16;

/**
 * @brief       绘制多选模式下的勾选框图标
 *
 * @param[in]   {checked} bool 是否勾选
 * @return      图标对象
 * @doxygen_sig_fp 8446cb77ddc33373
 */
QIcon make_checkbox_icon(bool checked)
{
    QPixmap pix(kIconSize, kIconSize);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box(2.5, 2.5, 11, 11);
    if (checked) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(QStringLiteral("#0969da")));
        painter.drawRoundedRect(box, 3, 3);
        painter.setPen(QPen(Qt::white, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawPolyline(QPolygonF() << QPointF(5, 8.2) << QPointF(7.2, 10.2) << QPointF(11, 5.8));
    } else {
        painter.setPen(QPen(QColor(QStringLiteral("#8c959f")), 1.2));
        painter.setBrush(Qt::white);
        painter.drawRoundedRect(box, 3, 3);
    }
    return QIcon(pix);
}

/**
 * @brief       绘制置顶图钉图标
 *
 * @return      图标对象
 * @doxygen_sig_fp 7278ab966e4afdcd
 */
QIcon make_pin_icon()
{
    QPixmap pix(kIconSize, kIconSize);
    pix.fill(Qt::transparent);
    QPainter painter(&pix);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor color(QStringLiteral("#57606a"));
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(QPointF(8, 5.5), 3.2, 3.2);
    painter.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(8, 8.5), QPointF(8, 14));
    return QIcon(pix);
}

/**
 * @brief       生成透明占位图标，使未置顶项的标题与置顶项对齐
 *
 * @return      图标对象
 * @doxygen_sig_fp b71a041384ada4fd
 */
QIcon make_blank_icon()
{
    QPixmap pix(kIconSize, kIconSize);
    pix.fill(Qt::transparent);
    return QIcon(pix);
}

} // namespace

/**
 * @brief       构造会话列表控件
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 1a9052c2dd663d90
 */
SessionListWidget::SessionListWidget(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("sessionListPanel"));
    setMinimumWidth(220);
    setMaximumWidth(360);

    m_checked_icon = make_checkbox_icon(true);
    m_unchecked_icon = make_checkbox_icon(false);
    m_pin_icon = make_pin_icon();
    m_blank_icon = make_blank_icon();

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(8);

    const QString outline_style = QStringLiteral(
        "QToolButton{border:1px solid #d0d7de;border-radius:6px;padding:3px 8px;background:#ffffff;color:#0969da;font-size:12px;}"
        "QToolButton:hover{background:#f3f4f6;}");

    QHBoxLayout *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    QLabel *title = new QLabel(QStringLiteral("会话"), this);
    title->setStyleSheet(QStringLiteral("color:#1f2328;font-size:15px;font-weight:600;"));
    header->addWidget(title);
    header->addStretch(1);

    m_select_button = new QToolButton(this);
    m_select_button->setText(QStringLiteral("多选"));
    m_select_button->setToolTip(QStringLiteral("批量选择会话"));
    m_select_button->setCursor(Qt::PointingHandCursor);
    m_select_button->setStyleSheet(outline_style);
    connect(m_select_button, &QToolButton::clicked, this, &SessionListWidget::on_select_mode_clicked);
    header->addWidget(m_select_button);

    m_new_button = new QToolButton(this);
    m_new_button->setText(QStringLiteral("＋ 新建"));
    m_new_button->setToolTip(QStringLiteral("新建会话"));
    m_new_button->setCursor(Qt::PointingHandCursor);
    m_new_button->setStyleSheet(outline_style);
    connect(m_new_button, &QToolButton::clicked, this, &SessionListWidget::on_new_clicked);
    header->addWidget(m_new_button);
    root->addLayout(header);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("sessionList"));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setStyleSheet(QStringLiteral(
        "QListWidget{background:transparent;border:none;outline:none;}"
        "QListWidget::item{padding:8px 8px;border-radius:6px;color:#1f2328;}"
        "QListWidget::item:hover{background:#eaeef2;}"
        "QListWidget::item:selected{background:#ddf4ff;color:#0550ae;}"));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setIconSize(QSize(kIconSize, kIconSize));
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_list, &QListWidget::currentItemChanged, this, &SessionListWidget::on_current_item_changed);
    connect(m_list, &QListWidget::itemSelectionChanged, this, &SessionListWidget::on_selection_changed);
    connect(m_list, &QListWidget::customContextMenuRequested, this, &SessionListWidget::on_context_menu_requested);
    m_list->viewport()->installEventFilter(this);
    root->addWidget(m_list, 1);

    const QString btn_style = QStringLiteral(
        "QToolButton{border:none;border-radius:5px;padding:4px 8px;color:#57606a;font-size:12px;}"
        "QToolButton:hover{background:#eaeef2;color:#1f2328;}");

    // 普通模式底部：重命名、删除当前会话
    m_normal_footer = new QWidget(this);
    QHBoxLayout *footer = new QHBoxLayout(m_normal_footer);
    footer->setContentsMargins(0, 0, 0, 0);
    footer->setSpacing(6);
    m_rename_button = new QToolButton(m_normal_footer);
    m_rename_button->setText(QStringLiteral("重命名"));
    m_rename_button->setCursor(Qt::PointingHandCursor);
    m_rename_button->setStyleSheet(btn_style);
    connect(m_rename_button, &QToolButton::clicked, this, &SessionListWidget::on_rename_clicked);
    footer->addWidget(m_rename_button);
    m_delete_button = new QToolButton(m_normal_footer);
    m_delete_button->setText(QStringLiteral("删除"));
    m_delete_button->setCursor(Qt::PointingHandCursor);
    m_delete_button->setStyleSheet(btn_style);
    connect(m_delete_button, &QToolButton::clicked, this, &SessionListWidget::on_delete_clicked);
    footer->addWidget(m_delete_button);
    footer->addStretch(1);
    root->addWidget(m_normal_footer);

    // 多选模式底部：已选数量、全选、批量删除
    m_select_footer = new QWidget(this);
    QHBoxLayout *select_footer = new QHBoxLayout(m_select_footer);
    select_footer->setContentsMargins(0, 0, 0, 0);
    select_footer->setSpacing(6);
    m_select_count_label = new QLabel(m_select_footer);
    m_select_count_label->setStyleSheet(QStringLiteral("color:#57606a;font-size:12px;"));
    select_footer->addWidget(m_select_count_label);
    select_footer->addStretch(1);
    m_select_all_button = new QToolButton(m_select_footer);
    m_select_all_button->setCursor(Qt::PointingHandCursor);
    m_select_all_button->setStyleSheet(btn_style);
    connect(m_select_all_button, &QToolButton::clicked, this, &SessionListWidget::on_select_all_clicked);
    select_footer->addWidget(m_select_all_button);
    m_batch_delete_button = new QToolButton(m_select_footer);
    m_batch_delete_button->setText(QStringLiteral("删除"));
    m_batch_delete_button->setCursor(Qt::PointingHandCursor);
    m_batch_delete_button->setStyleSheet(QStringLiteral(
        "QToolButton{border:none;border-radius:5px;padding:4px 8px;color:#cf222e;font-size:12px;}"
        "QToolButton:hover{background:#ffebe9;}"
        "QToolButton:disabled{color:#afb8c1;}"));
    connect(m_batch_delete_button, &QToolButton::clicked, this, &SessionListWidget::on_batch_delete_clicked);
    select_footer->addWidget(m_batch_delete_button);
    m_select_footer->setVisible(false);
    root->addWidget(m_select_footer);
}

/**
 * @brief       设置会话列表数据
 *
 * @param[in]   {sessions} const QVector<SessionMeta>& 会话摘要列表
 * @param[in]   {current_id} const QString& 当前选中 ID
 * @return      none
 * @doxygen_sig_fp 16ec5224da3a8b44
 */
void SessionListWidget::set_sessions(const QVector<SessionMeta> &sessions, const QString &current_id)
{
    // 多选模式下列表刷新时保留已勾选的会话
    const QStringList selected = m_selecting ? selected_ids() : QStringList();
    m_updating = true;
    m_list->clear();
    QListWidgetItem *current_item = nullptr;
    for (const SessionMeta &meta : sessions) {
        const QString title = meta.title.trimmed().isEmpty() ? QStringLiteral("新对话") : meta.title;
        QListWidgetItem *item = new QListWidgetItem(title, m_list);
        item->setData(Qt::UserRole, meta.id);
        item->setData(kPinnedRole, meta.pinned);
        item->setToolTip(QStringLiteral("更新于 %1").arg(meta.updatedAt.toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
        if (meta.id == current_id)
            current_item = item;
        if (selected.contains(meta.id))
            item->setSelected(true);
    }
    m_current_id = current_id;
    if (current_item && !m_selecting)
        m_list->setCurrentItem(current_item);
    m_updating = false;
    refresh_item_icons();
    const bool has_selection = m_list->currentItem() != nullptr;
    m_rename_button->setEnabled(has_selection);
    m_delete_button->setEnabled(has_selection);
    update_selection_state();
}

/**
 * @brief       获取列表项对应的会话 ID
 *
 * @param[in]   {item} QListWidgetItem* 列表项
 * @return      字符串结果
 * @doxygen_sig_fp 55b74e12df9d1be8
 */
QString SessionListWidget::item_id(QListWidgetItem *item) const
{
    if (!item)
        return QString();
    return item->data(Qt::UserRole).toString();
}

/**
 * @brief       返回当前选中会话 ID
 *
 * @return      字符串结果
 * @doxygen_sig_fp b4e8b7658541e24d
 */
QString SessionListWidget::current_id() const
{
    return m_current_id;
}

/**
 * @brief       获取多选模式下已勾选的会话 ID
 *
 * @return      会话 ID 列表
 * @doxygen_sig_fp f28ebd5c483e3173
 */
QStringList SessionListWidget::selected_ids() const
{
    QStringList ids;
    for (QListWidgetItem *item : m_list->selectedItems())
        ids << item_id(item);
    return ids;
}

/**
 * @brief       切换多选模式并恢复普通模式下的当前会话高亮
 *
 * @param[in]   {selecting} bool 是否进入多选模式
 * @return      none
 * @doxygen_sig_fp ee5c75f699171b7c
 */
void SessionListWidget::set_selecting(bool selecting)
{
    if (m_selecting == selecting)
        return;
    m_selecting = selecting;
    m_updating = true;
    m_list->clearSelection();
    m_list->setSelectionMode(selecting ? QAbstractItemView::MultiSelection : QAbstractItemView::SingleSelection);
    if (!selecting) {
        for (int i = 0; i < m_list->count(); ++i) {
            QListWidgetItem *item = m_list->item(i);
            if (item_id(item) == m_current_id) {
                m_list->setCurrentItem(item);
                break;
            }
        }
    }
    m_updating = false;

    m_new_button->setVisible(!selecting);
    m_select_button->setText(selecting ? QStringLiteral("取消") : QStringLiteral("多选"));
    m_normal_footer->setVisible(!selecting);
    m_select_footer->setVisible(selecting);
    const bool has_selection = m_list->currentItem() != nullptr;
    m_rename_button->setEnabled(has_selection);
    m_delete_button->setEnabled(has_selection);
    refresh_item_icons();
    update_selection_state();
}

/**
 * @brief       按当前模式刷新每个列表项的图标（勾选框或置顶标记）
 *
 * @return      none
 * @doxygen_sig_fp d010f35a9d1e9f86
 */
void SessionListWidget::refresh_item_icons()
{
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem *item = m_list->item(i);
        if (m_selecting)
            item->setIcon(item->isSelected() ? m_checked_icon : m_unchecked_icon);
        else
            item->setIcon(item->data(kPinnedRole).toBool() ? m_pin_icon : m_blank_icon);
    }
}

/**
 * @brief       刷新多选模式下的计数与按钮状态
 *
 * @return      none
 * @doxygen_sig_fp ff3eab48cb22ca6a
 */
void SessionListWidget::update_selection_state()
{
    const int selected = m_list->selectedItems().size();
    const bool all_selected = m_list->count() > 0 && selected == m_list->count();
    m_select_count_label->setText(QStringLiteral("已选 %1 项").arg(selected));
    m_select_all_button->setText(all_selected ? QStringLiteral("取消全选") : QStringLiteral("全选"));
    m_select_all_button->setEnabled(m_list->count() > 0);
    m_batch_delete_button->setEnabled(selected > 0);
}

/**
 * @brief       处理会话列表选中项变化
 *
 * @param[in]   {current} QListWidgetItem* 当前消息或列表项
 * @param[in]   {previous} QListWidgetItem* 上一个列表项
 * @return      none
 * @doxygen_sig_fp b9aa1c2200567d31
 */
void SessionListWidget::on_current_item_changed(QListWidgetItem *current, QListWidgetItem *previous)
{
    Q_UNUSED(previous);
    const bool has_selection = current != nullptr;
    m_rename_button->setEnabled(has_selection);
    m_delete_button->setEnabled(has_selection);
    if (m_updating || m_selecting || !current)
        return;
    const QString id = item_id(current);
    if (!id.isEmpty()) {
        m_current_id = id;
        emit session_selected(id);
    }
}

/**
 * @brief       处理多选列表的勾选变化
 *
 * @return      none
 * @doxygen_sig_fp d0045a0a2260c301
 */
void SessionListWidget::on_selection_changed()
{
    if (!m_selecting || m_updating)
        return;
    refresh_item_icons();
    update_selection_state();
}

/**
 * @brief       处理新建会话按钮点击
 *
 * @return      none
 * @doxygen_sig_fp 94a8397b5c2c475a
 */
void SessionListWidget::on_new_clicked()
{
    emit new_requested();
}

/**
 * @brief       切换多选模式
 *
 * @return      none
 * @doxygen_sig_fp aa081f69b082e813
 */
void SessionListWidget::on_select_mode_clicked()
{
    set_selecting(!m_selecting);
}

/**
 * @brief       处理全选或取消全选
 *
 * @return      none
 * @doxygen_sig_fp bbfbb7d9897ad51c
 */
void SessionListWidget::on_select_all_clicked()
{
    const bool all_selected = m_list->count() > 0 && m_list->selectedItems().size() == m_list->count();
    if (all_selected)
        m_list->clearSelection();
    else
        m_list->selectAll();
}

/**
 * @brief       弹出重命名对话框并发出请求
 *
 * @param[in]   {id} const QString& 会话 ID
 * @param[in]   {title} const QString& 当前标题
 * @return      none
 * @doxygen_sig_fp befde3e9aabe7c97
 */
void SessionListWidget::request_rename(const QString &id, const QString &title)
{
    bool ok = false;
    const QString text = QInputDialog::getText(this, QStringLiteral("重命名会话"), QStringLiteral("会话标题："),
                                               QLineEdit::Normal, title, &ok);
    if (ok && !text.trimmed().isEmpty() && !id.isEmpty())
        emit rename_requested(id, text.trimmed());
}

/**
 * @brief       弹出确认对话框
 *
 * @param[in]   {text} const QString& 提示文本
 * @return      用户是否确认
 * @doxygen_sig_fp 46d7552cf538d26e
 */
bool SessionListWidget::confirm(const QString &text)
{
    const auto reply = QMessageBox::question(this, QStringLiteral("删除会话"), text,
                                             QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    return reply == QMessageBox::Yes;
}

/**
 * @brief       处理会话重命名请求
 *
 * @return      none
 * @doxygen_sig_fp a74d0c3925587d12
 */
void SessionListWidget::on_rename_clicked()
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    request_rename(item_id(item), item->text());
}

/**
 * @brief       处理会话删除请求
 *
 * @return      none
 * @doxygen_sig_fp 2b2931e6b52b9a0a
 */
void SessionListWidget::on_delete_clicked()
{
    QListWidgetItem *item = m_list->currentItem();
    if (!item)
        return;
    const QString id = item_id(item);
    if (id.isEmpty())
        return;
    if (confirm(QStringLiteral("确定要删除“%1”吗？此操作无法撤销。").arg(item->text())))
        emit delete_requested(QStringList{id});
}

/**
 * @brief       处理多选模式下的批量删除
 *
 * @return      none
 * @doxygen_sig_fp 8cf858a9dac73ade
 */
void SessionListWidget::on_batch_delete_clicked()
{
    const QStringList ids = selected_ids();
    if (ids.isEmpty())
        return;
    if (!confirm(QStringLiteral("确定要删除选中的 %1 个会话吗？此操作无法撤销。").arg(ids.size())))
        return;
    set_selecting(false);
    emit delete_requested(ids);
}

/**
 * @brief       拦截列表视口的右键按下，避免右键改变当前会话
 *
 * @param[in]   {watched} QObject* 监听对象
 * @param[in]   {event} QEvent* 事件
 * @return      是否已处理
 * @doxygen_sig_fp 609a243dba76032f
 */
bool SessionListWidget::eventFilter(QObject *watched, QEvent *event)
{
    // 右键只用于弹出菜单；菜单事件由系统单独派发，不受此处影响
    if (watched == m_list->viewport() && event->type() == QEvent::MouseButtonPress
        && static_cast<QMouseEvent *>(event)->button() == Qt::RightButton)
        return true;
    return QWidget::eventFilter(watched, event);
}

/**
 * @brief       显示会话右键菜单
 *
 * @param[in]   {pos} const QPoint& 列表内坐标
 * @return      none
 * @doxygen_sig_fp 0b57a758acd7011d
 */
void SessionListWidget::on_context_menu_requested(const QPoint &pos)
{
    QListWidgetItem *item = m_list->itemAt(pos);
    if (!item || m_selecting)
        return;
    // 菜单为模态，期间列表可能被刷新，因此提前取出会话信息
    const QString id = item_id(item);
    const QString title = item->text();
    const bool pinned = item->data(kPinnedRole).toBool();

    QMenu menu(this);
    QAction *pin_action = menu.addAction(pinned ? QStringLiteral("取消置顶") : QStringLiteral("置顶"));
    QAction *rename_action = menu.addAction(QStringLiteral("重命名"));
    menu.addSeparator();
    QAction *delete_action = menu.addAction(QStringLiteral("删除"));
    QAction *chosen = menu.exec(m_list->mapToGlobal(pos));
    if (chosen == pin_action) {
        emit pin_requested(id, !pinned);
    } else if (chosen == rename_action) {
        request_rename(id, title);
    } else if (chosen == delete_action) {
        if (confirm(QStringLiteral("确定要删除“%1”吗？此操作无法撤销。").arg(title)))
            emit delete_requested(QStringList{id});
    }
}
