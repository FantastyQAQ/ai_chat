/**
 * @file        markdown_highlighter.h
 * @brief       Markdown 代码块高亮器接口声明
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

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextCharFormat>
#include <QVector>

/// 代码块基础语法高亮（通用关键字 / 字符串 / 数字 / 注释）
class MarkdownHighlighter : public QSyntaxHighlighter {
    Q_OBJECT
public:
    /**
     * @brief       构造代码高亮器并初始化高亮规则
     *
     */
    explicit MarkdownHighlighter(QTextDocument *document);

    /**
     * @brief       判断文本块是否为 Markdown 代码块
     *
     * @param[in]   {block} const QTextBlock& 消息内容块
     * @return      判断结果
     * @doxygen_sig_fp 7ee2972d382ea90f
     */
    static bool is_code_block(const QTextBlock &block);

protected:
    /**
     * @brief       高亮 Markdown 代码块
     *
     * @param[in]   {text} const QString& 文本内容
     * @return      none
     * @doxygen_sig_fp b279216d4b54714f
     */
    void highlightBlock(const QString &text) override;

private:
    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
    };

    QVector<Rule> m_rules;
    QRegularExpression m_comment_start;
    QRegularExpression m_comment_end;
};