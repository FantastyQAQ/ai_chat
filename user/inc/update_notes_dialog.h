/**
 * @file        update_notes_dialog.h
 * @brief       更新说明窗口声明：非模态展示更新记录
 * @author      lch
 * @version     1.0
 * @date        20261223
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261223    <td>1.0       <td>lch       <td>创建：参考现有 Qt 工程接入更新说明
 * </table>
 */
#pragma once

#include <QWidget>

class QTextBrowser;

/// 更新说明窗口：非模态展示 docs/README.zh_CN.md 的更新记录
class UpdateNotesDialog : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief       构造更新说明窗口并加载更新记录
     *
     */
    explicit UpdateNotesDialog(QWidget *parent = nullptr);
    /**
     * @brief       析构函数（使用默认实现）
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 900a9445108310e7
     */
    ~UpdateNotesDialog() override = default;

private:
    /**
     * @brief       读取资源中的 README 并截取更新记录章节
     *
     * @return      更新记录 Markdown 原文，未找到时为空串
     * @doxygen_sig_fp ff33ac30e15b0cea
     */
    static QString load_update_notes();
    /**
     * @brief       把更新记录 Markdown 片段转为简单 HTML
     *
     * @param[in]   {markdown} const QString& 更新记录原始 Markdown 文本
     * @return      QTextBrowser 可显示的 HTML 文本
     * @doxygen_sig_fp 874f7355e2caad4e
     */
    static QString convert_notes_to_html(const QString &markdown);

    QTextBrowser *m_browser = nullptr; ///< 正文浏览器
};
