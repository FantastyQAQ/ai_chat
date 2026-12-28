/**
 * @file        message_list_widget.h
 * @brief       消息列表控件接口声明：流式刷新合并与自动滚动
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

#include "message_widget.h"

#include <QHBoxLayout>
#include <QMap>
#include <QStringList>
#include <QScrollArea>
#include <QTimer>
#include <QVBoxLayout>

class MessageNavBar;

/// 消息列表：居中垂直排列 MessageWidget，右侧问题导航，约 50 ms 合并流式刷新，底部附近才自动滚动
class MessageListWidget : public QScrollArea {
    Q_OBJECT
public:
    /**
     * @brief       构造消息列表控件并初始化界面
     *
     */
    explicit MessageListWidget(QWidget *parent = nullptr);

    /**
     * @brief       设置消息列表数据
     *
     * @param[in]   {messages} const QVector<llm::Message>& 消息数组
     * @return      none
     * @doxygen_sig_fp 8e1ffeec20129679
     */
    void set_messages(const QVector<llm::Message> &messages);
    /**
     * @brief       安排一次合并界面刷新
     *
     * @param[in]   {index} int 索引
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      none
     * @doxygen_sig_fp 8e003349c2959220
     */
    void schedule_update(int index, const llm::Message &message);
    /**
     * @brief       立即刷新所有待更新消息
     *
     * @return      none
     * @doxygen_sig_fp 9778bd003fb9d8e6
     */
    void flush_updates();

signals:
    /**
     * @brief       信号：请求重试
     *
     * @param[in]   {index} int 重试消息下标
     * @return      none
     * @doxygen_sig_fp fba27328abc40c54
     */
    void retry_requested(int index);
    /**
     * @brief       信号：请求来源
     *
     * @param[in]   {index} int 消息下标
     * @param[in]   {sources} const QVector<llm::SourceItem>& 来源列表
     * @return      none
     * @doxygen_sig_fp ce35dc20be1dbdfb
     */
    void sources_requested(int index, const QVector<llm::SourceItem> &sources);

    /**
     * @brief       信号：消息内容列在视口中的左边界或宽度变化
     *
     * @param[in]   {left} int 内容列左边界
     * @param[in]   {width} int 内容列宽度
     * @return      none
     * @doxygen_sig_fp d64933c956365802
     */
    void content_layout_changed(int left, int width);

private slots:
    /**
     * @brief       合并刷新流式消息界面
     *
     * @return      none
     * @doxygen_sig_fp 2101ccb2d7f4b88c
     */
    void on_flush_timeout();

protected:
    /**
     * @brief       视口尺寸变化时摆放右侧导航条
     *
     * @param[in]   {watched} QObject* 监听对象
     * @param[in]   {event} QEvent* 事件
     * @return      是否已处理
     * @doxygen_sig_fp d7c1ad4cf5081963
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    /**
     * @brief       判断视图是否接近底部
     *
     * @return      判断结果
     * @doxygen_sig_fp 92f5c6f5d5979424
     */
    bool is_near_bottom() const;
    /**
     * @brief       滚动到底部，并在布局稳定前持续保持底部
     *
     * @return      none
     * @doxygen_sig_fp ff2e837b6aab54e5
     */
    void scroll_to_bottom();
    /**
     * @brief       刷新空会话提示
     *
     * @return      none
     * @doxygen_sig_fp 1292ca7f90273c5e
     */
    void update_empty_state();
    /**
     * @brief       按用户消息重建右侧导航条
     *
     * @return      none
     * @doxygen_sig_fp f53472a2c6baa07a
     */
    void rebuild_nav();
    /**
     * @brief       按当前滚动位置刷新导航高亮
     *
     * @return      none
     * @doxygen_sig_fp 0c2cb19e4df7a691
     */
    void update_nav_current();
    /**
     * @brief       滚动到导航条中第 nav_index 个用户问题
     *
     * @param[in]   {nav_index} int 导航条下标
     * @return      none
     * @doxygen_sig_fp d70c388bd578520e
     */
    void scroll_to_user_message(int nav_index);
    /**
     * @brief       分时构建一批消息控件，未完成时让出事件循环，完成后刷新导航并贴底
     *
     * @return      none
     * @doxygen_sig_fp 71c207b32a78a532
     */
    void build_batch();
    /**
     * @brief       构建完成后持续对齐到底部，直到布局稳定或用户主动滚动
     *
     * @return      none
     * @doxygen_sig_fp 0bc655a3d4ec903a
     */
    void settle_scroll_to_bottom();

    /**
     * @brief       按视口宽度更新消息列外层左右留白
     *
     * @return      none
     * @doxygen_sig_fp a397921130d34a98
     */
    void update_outer_margins();

    /**
     * @brief       消息列几何变化时向外发出最新的左边界与宽度
     *
     * @return      none
     * @doxygen_sig_fp 48c4a21dcdfcc021
     */
    void emit_content_layout();

    QWidget *m_container = nullptr;
    QWidget *m_column = nullptr;
    QHBoxLayout *m_outer_layout = nullptr;
    QVBoxLayout *m_layout = nullptr;
    int m_last_emit_left = -1;   ///< 上次发出的内容列左边界，避免重复发信号
    int m_last_emit_width = -1;  ///< 上次发出的内容列宽度
    QLabel *m_empty_label = nullptr;
    MessageNavBar *m_nav = nullptr;
    QVector<MessageWidget *> m_widgets;
    QStringList m_rendered_ids;  // 当前列表已渲染消息的稳定 ID，用于判断纯尾部追加
    QVector<int> m_user_slots;   // 导航条各条目对应的 m_widgets 下标
    QTimer m_flush_timer;
    QTimer m_bottom_timer;           // 布局稳定计时，期间范围变化继续贴底
    bool m_scroll_bottom_pending = false;
    int m_scroll_generation = 0;     // 贴底会话代次，切换会话/新滚动时使旧回调失效
    QMap<int, llm::Message> m_pending;
    QVector<llm::Message> m_build_source;  // 分批构建使用的消息快照（构建完成后清空）
    int m_build_next = 0;                  // 已构建消息的最小下标（从末尾向前构建，m_widgets 对应 [m_build_next, 末尾)）
    QTimer m_build_timer;                  // 分批构建的下一轮调度
};