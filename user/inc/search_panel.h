/**
 * @file        search_panel.h
 * @brief       来源抽屉控件接口声明：展示搜索来源与引用列表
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

#include "llm/llm_types.h"

#include <QFrame>
#include <QLabel>
#include <QTextBrowser>
#include <QToolButton>
#include <QUrl>
#include <QVector>

/// 右侧来源抽屉：展示当前回答的搜索来源/引用列表
class SearchPanel : public QFrame {
    Q_OBJECT
public:
    /**
     * @brief       构造来源抽屉控件并初始化界面
     *
     */
    explicit SearchPanel(QWidget *parent = nullptr);

    /**
     * @brief       设置来源
     *
     * @param[in]   {sources} const QVector<llm::SourceItem>& 来源列表
     * @return      none
     * @doxygen_sig_fp 1739b9cd43e4ee96
     */
    void set_sources(const QVector<llm::SourceItem> &sources);
    /**
     * @brief       清空来源展示
     *
     * @return      none
     * @doxygen_sig_fp b306c86479ad7fd5
     */
    void clear_sources();
    /**
     * @brief       返回来源数量
     *
     * @return      来源数量
     * @doxygen_sig_fp 316de99d95f340f2
     */
    int source_count() const { return m_sources.size(); }

signals:
    /**
     * @brief       信号：请求关闭面板
     *
     * @return      none
     * @doxygen_sig_fp d64ebc1a280b717b
     */
    void close_requested();

private slots:
    /**
     * @brief       处理正文链接点击
     *
     * @param[in]   {url} const QUrl& 请求地址
     * @return      none
     * @doxygen_sig_fp 36798a2a52d1f584
     */
    void on_anchor_clicked(const QUrl &url);

private:
    QLabel *m_title = nullptr;
    QTextBrowser *m_view = nullptr;
    QToolButton *m_close = nullptr;
    QVector<llm::SourceItem> m_sources;
};