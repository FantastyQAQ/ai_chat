/**
 * @file        token_stats_line.h
 * @brief       输入框下方统计胶囊栏接口：会话统计、Token 用量与实时 Token 统计
 * @author      lch
 * @version     1.0
 * @date        20261229
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261229    <td>1.0       <td>lch       <td>创建（移植自 dsh-live-token-stats 与 deepseek-harness ui-chat 统计胶囊）
 * </table>
 */
#pragma once

#include "token_stats_tracker.h"

#include <QWidget>

class QFrame;
class QGridLayout;
class QLabel;
class QToolButton;

/// 输入框下方统计状态带：会话统计、Token 用量与实时 Token 统计三个胶囊及详情面板
class TokenStatsLine : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief       构造统计状态带
     *
     * @param[in]   {parent} QWidget*= 父对象
     */
    explicit TokenStatsLine(QWidget *parent = nullptr);

    /**
     * @brief       按最新快照刷新全部胶囊与已打开的详情面板
     *
     * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 实时快照
     * @return      none
     * @doxygen_sig_fp 891c8c0f83a9e68d
     */
    void set_snapshot(const LiveTokenStatsSnapshot &snapshot);

protected:
    /**
     * @brief       监听详情面板按键，Esc 关闭
     *
     * @param[in]   {watched} QObject* 被监听对象
     * @param[in]   {event} QEvent* 事件
     * @return      是否已处理
     * @doxygen_sig_fp d7c1ad4cf5081963
     */
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct StatItem {
        QString label;
        QString value;
    };

    struct PillView {
        QVector<StatItem> items;
        QVector<StatItem> summary;
        bool detailed = false;
        bool visible = true;
        QString icon_label;
        QString panel_title_value;
    };

    enum class PanelKind { None, Live, Activity, Usage };

    /**
     * @brief       创建统计胶囊按钮
     *
     * @param[in]   {name} const QString& 对象名
     * @return      按钮控件
     * @doxygen_sig_fp 598328db306758f9
     */
    QToolButton *make_pill(const QString &name);

    /**
     * @brief       生成实时 Token 统计胶囊视图
     *
     * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 快照
     * @return      胶囊视图
     * @doxygen_sig_fp 4d8f8152e290f37c
     */
    PillView build_live_view(const LiveTokenStatsSnapshot &snapshot) const;

    /**
     * @brief       生成会话统计胶囊视图（对应 harness sessionStats）
     *
     * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 快照
     * @return      胶囊视图
     * @doxygen_sig_fp 9e55753767a34807
     */
    PillView build_activity_view(const LiveTokenStatsSnapshot &snapshot) const;

    /**
     * @brief       生成 Token 用量胶囊视图（对应 harness tokenUsage）
     *
     * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 快照
     * @return      胶囊视图
     * @doxygen_sig_fp 0cacaadeed85afd1
     */
    PillView build_usage_view(const LiveTokenStatsSnapshot &snapshot) const;

    /**
     * @brief       把视图应用到胶囊按钮
     *
     * @param[in]   {pill} QToolButton* 胶囊按钮
     * @param[in]   {view} const PillView& 胶囊视图
     * @return      none
     * @doxygen_sig_fp 73f579cfc2f2e01d
     */
    void apply_pill(QToolButton *pill, const PillView &view);

    /**
     * @brief       打开或切换详情面板
     *
     * @param[in]   {kind} PanelKind 面板类型
     * @param[in]   {anchor} QToolButton* 锚点胶囊
     * @return      none
     * @doxygen_sig_fp d6333146871c4b86
     */
    void open_panel(PanelKind kind, QToolButton *anchor);

    /**
     * @brief       按当前快照重建并定位已打开的详情面板
     *
     * @return      none
     * @doxygen_sig_fp 52182e77832aa525
     */
    void refresh_panel();

    /**
     * @brief       收起详情面板
     *
     * @return      none
     * @doxygen_sig_fp 52a57c81ed9af74e
     */
    void hide_panel();

    QToolButton *m_activity_pill = nullptr;
    QToolButton *m_usage_pill = nullptr;
    QToolButton *m_live_pill = nullptr;
    PillView m_activity_view;
    PillView m_usage_view;
    PillView m_live_view;

    QFrame *m_popup = nullptr;
    QLabel *m_panel_icon = nullptr;
    QLabel *m_panel_title = nullptr;
    QLabel *m_panel_value = nullptr;
    QGridLayout *m_panel_grid = nullptr;
    PanelKind m_panel_kind = PanelKind::None;
    QToolButton *m_panel_anchor = nullptr;
};
