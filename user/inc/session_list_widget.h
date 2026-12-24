/**
 * @file        session_list_widget.h
 * @brief       左侧会话列表控件接口声明：右键菜单、置顶与多选删除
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
#pragma once

#include "session_store.h"

#include <QIcon>
#include <QListWidget>
#include <QStringList>
#include <QToolButton>
#include <QWidget>

class QLabel;
class QListWidgetItem;

/// 左侧会话列表：新建、多选批量删除、右键置顶/重命名/删除，置顶会话排在前面
class SessionListWidget : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief       构造会话列表控件并初始化界面
     *
     */
    explicit SessionListWidget(QWidget *parent = nullptr);

    /**
     * @brief       设置会话列表数据
     *
     * @param[in]   {sessions} const QVector<SessionMeta>& 会话摘要列表
     * @param[in]   {current_id} const QString& 当前选中 ID
     * @return      none
     * @doxygen_sig_fp e2baa04830977fa3
     */
    void set_sessions(const QVector<SessionMeta> &sessions, const QString &current_id);
    /**
     * @brief       返回当前选中会话 ID
     *
     * @return      字符串结果
     * @doxygen_sig_fp 1a9b12651a01a1f6
     */
    QString current_id() const;

signals:
    /**
     * @brief       信号：请求新建会话
     *
     * @return      none
     * @doxygen_sig_fp 3bef7f014949df28
     */
    void new_requested();
    /**
     * @brief       信号：会话被选中
     *
     * @param[in]   {id} const QString& 选中的会话 ID
     * @return      none
     * @doxygen_sig_fp cf916add342066b9
     */
    void session_selected(const QString &id);
    /**
     * @brief       信号：请求重命名会话
     *
     * @param[in]   {id} const QString& 会话 ID
     * @param[in]   {title} const QString& 新的会话标题
     * @return      none
     * @doxygen_sig_fp 92cfed4631b609ac
     */
    void rename_requested(const QString &id, const QString &title);
    /**
     * @brief       信号：请求删除会话（单个或多选）
     *
     * @param[in]   {ids} const QStringList& 待删除的会话 ID 列表
     * @return      none
     * @doxygen_sig_fp eeb306f7db99d401
     */
    void delete_requested(const QStringList &ids);
    /**
     * @brief       信号：请求置顶或取消置顶
     *
     * @param[in]   {id} const QString& 会话 ID
     * @param[in]   {pinned} bool 目标置顶状态
     * @return      none
     * @doxygen_sig_fp 6d31e66039072319
     */
    void pin_requested(const QString &id, bool pinned);

private slots:
    /**
     * @brief       处理会话列表选中项变化
     *
     * @param[in]   {current} QListWidgetItem* 当前消息或列表项
     * @param[in]   {previous} QListWidgetItem* 上一个列表项
     * @return      none
     * @doxygen_sig_fp 1bcf69df23f8bff5
     */
    void on_current_item_changed(QListWidgetItem *current, QListWidgetItem *previous);
    /**
     * @brief       处理多选列表的勾选变化
     *
     * @return      none
     * @doxygen_sig_fp 606d44bdfa6fd627
     */
    void on_selection_changed();
    /**
     * @brief       处理新建会话按钮点击
     *
     * @return      none
     * @doxygen_sig_fp c5b0ee621a275a91
     */
    void on_new_clicked();
    /**
     * @brief       切换多选模式
     *
     * @return      none
     * @doxygen_sig_fp 6d8cde56cd50383d
     */
    void on_select_mode_clicked();
    /**
     * @brief       处理全选或取消全选
     *
     * @return      none
     * @doxygen_sig_fp 0635bf2cf4cae3a9
     */
    void on_select_all_clicked();
    /**
     * @brief       处理会话重命名请求
     *
     * @return      none
     * @doxygen_sig_fp fcdf885e1e1984aa
     */
    void on_rename_clicked();
    /**
     * @brief       处理会话删除请求
     *
     * @return      none
     * @doxygen_sig_fp 7874c06a8f5c6193
     */
    void on_delete_clicked();
    /**
     * @brief       处理多选模式下的批量删除
     *
     * @return      none
     * @doxygen_sig_fp 349026f44531d411
     */
    void on_batch_delete_clicked();
    /**
     * @brief       显示会话右键菜单
     *
     * @param[in]   {pos} const QPoint& 列表内坐标
     * @return      none
     * @doxygen_sig_fp c5d16a5817d9c3c4
     */
    void on_context_menu_requested(const QPoint &pos);

protected:
    /**
     * @brief       拦截列表视口的右键按下，避免右键改变当前会话
     *
     * @param[in]   {watched} QObject* 监听对象
     * @param[in]   {event} QEvent* 事件
     * @return      是否已处理
     * @doxygen_sig_fp d7c1ad4cf5081963
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /**
     * @brief       获取列表项对应的会话 ID
     *
     * @param[in]   {item} QListWidgetItem* 列表项
     * @return      字符串结果
     * @doxygen_sig_fp a6098f52801f8cf6
     */
    QString item_id(QListWidgetItem *item) const;
    /**
     * @brief       获取多选模式下已勾选的会话 ID
     *
     * @return      会话 ID 列表
     * @doxygen_sig_fp 7de0cbfadf3420ac
     */
    QStringList selected_ids() const;
    /**
     * @brief       切换多选模式并恢复普通模式下的当前会话高亮
     *
     * @param[in]   {selecting} bool 是否进入多选模式
     * @return      none
     * @doxygen_sig_fp b0f006fe2f1102cf
     */
    void set_selecting(bool selecting);
    /**
     * @brief       按当前模式刷新每个列表项的图标（勾选框或置顶标记）
     *
     * @return      none
     * @doxygen_sig_fp f0ecf58dbc04326a
     */
    void refresh_item_icons();
    /**
     * @brief       刷新多选模式下的计数与按钮状态
     *
     * @return      none
     * @doxygen_sig_fp 8a651b4883cda7f0
     */
    void update_selection_state();
    /**
     * @brief       弹出重命名对话框并发出请求
     *
     * @param[in]   {id} const QString& 会话 ID
     * @param[in]   {title} const QString& 当前标题
     * @return      none
     * @doxygen_sig_fp 07cae326026cae23
     */
    void request_rename(const QString &id, const QString &title);
    /**
     * @brief       弹出确认对话框
     *
     * @param[in]   {text} const QString& 提示文本
     * @return      用户是否确认
     * @doxygen_sig_fp 2ff20b5301674644
     */
    bool confirm(const QString &text);

    QListWidget *m_list = nullptr;
    QToolButton *m_new_button = nullptr;
    QToolButton *m_select_button = nullptr;
    QWidget *m_normal_footer = nullptr;
    QToolButton *m_rename_button = nullptr;
    QToolButton *m_delete_button = nullptr;
    QWidget *m_select_footer = nullptr;
    QLabel *m_select_count_label = nullptr;
    QToolButton *m_select_all_button = nullptr;
    QToolButton *m_batch_delete_button = nullptr;
    QIcon m_checked_icon;
    QIcon m_unchecked_icon;
    QIcon m_pin_icon;
    QIcon m_blank_icon;
    QString m_current_id;
    bool m_updating = false;
    bool m_selecting = false;
};
