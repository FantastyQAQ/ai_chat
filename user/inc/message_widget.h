/**
 * @file        message_widget.h
 * @brief       单条消息控件接口声明：用户气泡与助手消息展示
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
#include <QVBoxLayout>
#include <QWidget>

class MarkdownHighlighter;
class QPushButton;

/// 单条消息展示：用户气泡 / 助手（思考折叠、工具时间线、Markdown 正文、来源、错误重试）
class MessageWidget : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief       构造单条消息控件并初始化界面
     *
     */
    explicit MessageWidget(QWidget *parent = nullptr);

    /**
     * @brief       设置当前选中项
     *
     * @param[in]   {index} int 消息下标
     * @return      none
     * @doxygen_sig_fp 5365cbea18df7b99
     */
    void set_index(int index) { m_index = index; }
    /**
     * @brief       获取索引
     *
     * @return      当前消息下标
     * @doxygen_sig_fp 1178796158282fa3
     */
    int index() const { return m_index; }

    /**
     * @brief       设置单条消息数据
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      none
     * @doxygen_sig_fp 432dd4033cc00bc6
     */
    void set_message(const llm::Message &message);
    /**
     * @brief       获取消息
     *
     * @return      当前消息引用
     * @doxygen_sig_fp de1e1e2b0691cca3
     */
    const llm::Message &message() const { return m_message; }

    /**
     * @brief       从消息块收集来源列表
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      结果
     * @doxygen_sig_fp b25f6ce31a962158
     */
    static QVector<llm::SourceItem> collect_sources(const llm::Message &message);
    /**
     * @brief       格式化大小
     *
     * @param[in]   {bytes} qint64 数值参数
     * @return      字符串结果
     * @doxygen_sig_fp de19d05ae47379c9
     */
    static QString format_size(qint64 bytes);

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

protected:
    /**
     * @brief       监听正文与来源视口尺寸变化以同步文档宽度与高度
     *
     * @param[in]   {watched} QObject* 被监视对象
     * @param[in]   {event} QEvent* 事件对象
     * @return      事件是否已处理
     * @doxygen_sig_fp d7c1ad4cf5081963
     */
    bool eventFilter(QObject *watched, QEvent *event) override;
    /**
     * @brief       处理控件尺寸变化事件
     *
     * @param[in]   {event} QResizeEvent* 事件对象
     * @return      none
     * @doxygen_sig_fp eae49f7ec9f96b14
     */
    void resizeEvent(QResizeEvent *event) override;

private slots:
    /**
     * @brief       处理正文锚点点击
     *
     * @param[in]   {url} const QUrl& 请求地址
     * @return      none
     * @doxygen_sig_fp 243e621434b39614
     */
    void on_content_anchor_clicked(const QUrl &url);
    /**
     * @brief       处理来源区域链接点击
     *
     * @param[in]   {url} const QUrl& 请求地址
     * @return      none
     * @doxygen_sig_fp 5a86a71bcd7c6754
     */
    void on_sources_anchor_clicked(const QUrl &url);
    /**
     * @brief       响应深度思考开关切换
     *
     * @param[in]   {checked} bool 是否勾选
     * @return      none
     * @doxygen_sig_fp 051a424ace26d127
     */
    void on_thinking_toggled(bool checked);
    /**
     * @brief       响应来源折叠开关切换
     *
     * @param[in]   {checked} bool 是否展开
     * @return      none
     * @doxygen_sig_fp 4f781ad63f4863b1
     */
    void on_sources_toggled(bool checked);

private:
    /**
     * @brief       清空消息控件
     *
     * @return      none
     * @doxygen_sig_fp 97c1ac15c864aea9
     */
    void clear_widget();
    /**
     * @brief       构建用户消息参数
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      none
     * @doxygen_sig_fp e979f7c282029a83
     */
    void build_user(const llm::Message &message);
    /**
     * @brief       构建助手消息参数
     *
     * @return      none
     * @doxygen_sig_fp d100b3361397e1c6
     */
    void build_assistant();
    /**
     * @brief       刷新助手消息控件展示
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      none
     * @doxygen_sig_fp b1a147bbbf1dad32
     */
    void update_assistant(const llm::Message &message);
    /**
     * @brief       刷新工具步骤时间线
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      工具步骤数量
     * @doxygen_sig_fp ff2bc2309a37dc31
     */
    int update_tools(const llm::Message &message);
    /**
     * @brief       刷新来源列表
     *
     * @param[in]   {sources} const QVector<llm::SourceItem>& 来源列表
     * @return      none
     * @doxygen_sig_fp a125bd58c319fbc9
     */
    void update_sources(const QVector<llm::SourceItem> &sources);
    /**
     * @brief       刷新错误提示与重试按钮
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      none
     * @doxygen_sig_fp bb2251c7de63e47e
     */
    void update_error(const llm::Message &message);
    /**
     * @brief       按内容调整消息控件高度
     *
     * @return      none
     * @doxygen_sig_fp b873f215ad4e8dbd
     */
    void adjust_heights();
    /**
     * @brief       从消息块构建展示用 Markdown
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      字符串结果
     * @doxygen_sig_fp 3bf0f2f35c665851
     */
    QString build_display_markdown(const llm::Message &message) const;

    /**
     * @brief       构建用于复制的纯 Markdown 正文
     *
     * @param[in]   {message} const llm::Message& 消息对象
     * @return      不含引用链接与尾注的纯 Markdown 文本
     * @doxygen_sig_fp caddf231b0c711b2
     */
    QString build_plain_markdown(const llm::Message &message) const;

    /**
     * @brief       按正文代码块位置复用并摆放右上角悬浮复制按钮
     *
     * @return      none
     * @doxygen_sig_fp f20e8f3867e6d6f7
     */
    void update_code_copy_buttons();

    /**
     * @brief       销毁全部代码块悬浮复制按钮
     *
     * @return      none
     * @doxygen_sig_fp 8a8db688f1baa023
     */
    void clear_code_copy_buttons();

    /**
     * @brief       按文本实际像素宽度与列宽更新用户气泡宽度
     *
     * @return      none
     * @doxygen_sig_fp e8386eaed2c53496
     */
    void update_user_bubble_width();

    int m_index = -1;
    llm::Message m_message;
    QString m_role;
    bool m_built = false;
    bool m_thinking_expanded = false;
    bool m_has_process = false;
    bool m_sources_expanded = false;
    QString m_last_thinking_text;  // 上次写入思考框的文本，未变化时跳过 setPlainText
    QString m_last_markdown;       // 上次写入正文的 Markdown，未变化时跳过 setMarkdown
    QString m_last_copy_text;      // 当前「复制」按钮对应的纯 Markdown 正文
    QVector<QToolButton *> m_code_copy_buttons;  // 代码块悬浮复制按钮（复用，避免流式刷新反复重建丢失点击）

    QVBoxLayout *m_root = nullptr;
    MarkdownHighlighter *m_highlighter = nullptr;

    // 助手部件
    QToolButton *m_thinking_toggle = nullptr;
    QWidget *m_process_body = nullptr;
    QTextBrowser *m_thinking_view = nullptr;
    QWidget *m_tool_container = nullptr;
    QVBoxLayout *m_tool_layout = nullptr;
    QTextBrowser *m_content = nullptr;
    QToolButton *m_sources_toggle = nullptr;
    QTextBrowser *m_sources_view = nullptr;
    QWidget *m_error_bar = nullptr;
    QLabel *m_error_label = nullptr;
    QPushButton *m_retry_button = nullptr;
    QFrame *m_user_bubble = nullptr; ///< 用户气泡外框（非用户消息或清理后为 nullptr）
    QLabel *m_user_label = nullptr;  ///< 用户气泡正文标签
    QWidget *m_footer_row = nullptr;
    QToolButton *m_copy_button = nullptr;
    QLabel *m_meta_label = nullptr;
};