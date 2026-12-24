/**
 * @file        message_nav_bar.h
 * @brief       消息导航控件接口声明：右侧问题刻度条与悬停问题列表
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
#pragma once

#include <QStringList>
#include <QTimer>
#include <QWidget>

class QEnterEvent;
class QListWidget;
class QMouseEvent;
class QPaintEvent;

/// 右侧导航：每个用户问题一条刻度，悬停显示问题列表，点击跳转到对应消息
class MessageNavBar : public QWidget {
    Q_OBJECT
public:
    /// 导航条宽度（像素）
    static constexpr int kBarWidth = 28;

    /**
     * @brief       构造导航控件
     *
     * @param[in]   {parent} QWidget* 父对象（消息列表视口）
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 6a90118962154f4d
     */
    explicit MessageNavBar(QWidget *parent = nullptr);

    /**
     * @brief       设置问题列表
     *
     * @param[in]   {titles} const QStringList& 每个用户问题的展示文本
     * @return      none
     * @doxygen_sig_fp ea480ea089dbc01f
     */
    void set_titles(const QStringList &titles);
    /**
     * @brief       设置当前高亮的问题
     *
     * @param[in]   {index} int 问题下标，-1 表示无高亮
     * @return      none
     * @doxygen_sig_fp 214acd8bdbb7d855
     */
    void set_current(int index);

signals:
    /**
     * @brief       信号：请求跳转到某个问题
     *
     * @param[in]   {index} int 问题下标
     * @return      none
     */
    void jump_requested(int index);

protected:
    /**
     * @brief       绘制刻度
     *
     * @param[in]   {event} QPaintEvent* 绘制事件
     * @return      none
     * @doxygen_sig_fp fe0684bc4def15ff
     */
    void paintEvent(QPaintEvent *event) override;
    /**
     * @brief       处理点击，跳转到最近的刻度
     *
     * @param[in]   {event} QMouseEvent* 鼠标事件
     * @return      none
     * @doxygen_sig_fp fd56fca16b5ed5e4
     */
    void mouseReleaseEvent(QMouseEvent *event) override;
    /**
     * @brief       鼠标进入时显示问题列表
     *
     * @param[in]   {event} QEnterEvent* 进入事件
     * @return      none
     * @doxygen_sig_fp 55aea15ee04b2cd8
     */
    void enterEvent(QEnterEvent *event) override;
    /**
     * @brief       鼠标离开时延迟隐藏问题列表
     *
     * @param[in]   {event} QEvent* 离开事件
     * @return      none
     * @doxygen_sig_fp 105a827e593e8b7e
     */
    void leaveEvent(QEvent *event) override;
    /**
     * @brief       监听问题列表的进入与离开，避免移入列表时被隐藏
     *
     * @param[in]   {watched} QObject* 监听对象
     * @param[in]   {event} QEvent* 事件
     * @return      是否已处理
     * @doxygen_sig_fp d7c1ad4cf5081963
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /**
     * @brief       获取刻度间距
     *
     * @return      间距（像素）
     * @doxygen_sig_fp 6d48309eb5d6bd08
     */
    int get_tick_step() const;
    /**
     * @brief       获取指定刻度的纵坐标
     *
     * @param[in]   {index} int 刻度下标
     * @return      纵坐标
     * @doxygen_sig_fp f1c0d382afab81d5
     */
    int get_tick_y(int index) const;
    /**
     * @brief       获取离纵坐标最近的刻度下标
     *
     * @param[in]   {y} int 纵坐标
     * @return      刻度下标
     * @doxygen_sig_fp f079545c99d7a276
     */
    int get_nearest_tick(int y) const;
    /**
     * @brief       显示问题列表并定位到导航条左侧
     *
     * @return      none
     * @doxygen_sig_fp 8e60e698200d580b
     */
    void show_popup();

    QStringList m_titles;
    int m_current = -1;
    QListWidget *m_popup = nullptr;
    QTimer m_hide_timer;
};
