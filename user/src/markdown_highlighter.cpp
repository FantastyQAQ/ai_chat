/**
 * @file        markdown_highlighter.cpp
 * @brief       Markdown 代码块高亮器实现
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
#include "markdown_highlighter.h"

#include "theme.h"

#include <QColor>
#include <QFont>
#include <QStringList>

/**
 * @brief       构造 Markdown 代码高亮器
 *
 * @param[in]   {document} QTextDocument* 输出参数
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 79989ed0b4b32e06
 */
MarkdownHighlighter::MarkdownHighlighter(QTextDocument *document)
    : QSyntaxHighlighter(document)
{
    QTextCharFormat keyword_fmt;
    keyword_fmt.setForeground(Theme::color(QStringLiteral("#cf222e")));
    keyword_fmt.setFontWeight(QFont::Bold);

    static const QStringList keywords = {
        QStringLiteral("\\bauto\\b"), QStringLiteral("\\bbool\\b"), QStringLiteral("\\bbreak\\b"),
        QStringLiteral("\\bcase\\b"), QStringLiteral("\\bcatch\\b"), QStringLiteral("\\bchar\\b"),
        QStringLiteral("\\bclass\\b"), QStringLiteral("\\bconst\\b"), QStringLiteral("\\bconstexpr\\b"),
        QStringLiteral("\\bcontinue\\b"), QStringLiteral("\\bdefault\\b"), QStringLiteral("\\bdelete\\b"),
        QStringLiteral("\\bdo\\b"), QStringLiteral("\\bdouble\\b"), QStringLiteral("\\belse\\b"),
        QStringLiteral("\\benum\\b"), QStringLiteral("\\bexplicit\\b"), QStringLiteral("\\bexport\\b"),
        QStringLiteral("\\bextern\\b"), QStringLiteral("\\bfalse\\b"), QStringLiteral("\\bfloat\\b"),
        QStringLiteral("\\bfor\\b"), QStringLiteral("\\bfriend\\b"), QStringLiteral("\\bfrom\\b"),
        QStringLiteral("\\bfunction\\b"), QStringLiteral("\\bif\\b"), QStringLiteral("\\bimport\\b"),
        QStringLiteral("\\bin\\b"), QStringLiteral("\\binline\\b"), QStringLiteral("\\bint\\b"),
        QStringLiteral("\\binterface\\b"), QStringLiteral("\\bnamespace\\b"), QStringLiteral("\\bnew\\b"),
        QStringLiteral("\\bnullptr\\b"), QStringLiteral("\\bNULL\\b"), QStringLiteral("\\bNone\\b"),
        QStringLiteral("\\boperator\\b"), QStringLiteral("\\boverride\\b"), QStringLiteral("\\bpackage\\b"),
        QStringLiteral("\\bpass\\b"), QStringLiteral("\\bprivate\\b"), QStringLiteral("\\bprotected\\b"),
        QStringLiteral("\\bpublic\\b"), QStringLiteral("\\breturn\\b"), QStringLiteral("\\bshort\\b"),
        QStringLiteral("\\bstatic\\b"), QStringLiteral("\\bstruct\\b"), QStringLiteral("\\bsuper\\b"),
        QStringLiteral("\\bswitch\\b"), QStringLiteral("\\btemplate\\b"), QStringLiteral("\\bthis\\b"),
        QStringLiteral("\\bthrow\\b"), QStringLiteral("\\btrue\\b"), QStringLiteral("\\btry\\b"),
        QStringLiteral("\\btypedef\\b"), QStringLiteral("\\btypename\\b"), QStringLiteral("\\busing\\b"),
        QStringLiteral("\\bvirtual\\b"), QStringLiteral("\\bvoid\\b"), QStringLiteral("\\bvolatile\\b"),
        QStringLiteral("\\bwhile\\b"), QStringLiteral("\\bwith\\b"), QStringLiteral("\\byield\\b"),
        QStringLiteral("\\basync\\b"), QStringLiteral("\\bawait\\b"), QStringLiteral("\\blet\\b"),
        QStringLiteral("\\bvar\\b"), QStringLiteral("\\bdef\\b"), QStringLiteral("\\belif\\b"),
        QStringLiteral("\\blambda\\b"), QStringLiteral("\\bprint\\b"), QStringLiteral("\\bself\\b"),
        QStringLiteral("\\bint\\b"), QStringLiteral("\\bString\\b"), QStringLiteral("\\bfn\\b"),
        QStringLiteral("\\bmatch\\b"), QStringLiteral("\\bmod\\b"), QStringLiteral("\\bpub\\b"),
        QStringLiteral("\\bimpl\\b"), QStringLiteral("\\btrait\\b"), QStringLiteral("\\buse\\b")
    };
    for (const QString &kw : keywords) {
        Rule r;
        r.pattern = QRegularExpression(kw);
        r.format = keyword_fmt;
        m_rules.append(r);
    }

    QTextCharFormat string_fmt;
    string_fmt.setForeground(Theme::color(QStringLiteral("#0a3069")));
    Rule string_rule;
    string_rule.pattern = QRegularExpression(QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\""));
    string_rule.format = string_fmt;
    m_rules.append(string_rule);
    Rule single_quote;
    single_quote.pattern = QRegularExpression(QStringLiteral("'(?:\\\\.|[^'\\\\])*'"));
    single_quote.format = string_fmt;
    m_rules.append(single_quote);
    Rule backtick;
    backtick.pattern = QRegularExpression(QStringLiteral("`[^`]*`"));
    backtick.format = string_fmt;
    m_rules.append(backtick);

    QTextCharFormat number_fmt;
    number_fmt.setForeground(Theme::color(QStringLiteral("#0550ae")));
    Rule number_rule;
    number_rule.pattern = QRegularExpression(QStringLiteral("\\b\\d+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?\\b"));
    number_rule.format = number_fmt;
    m_rules.append(number_rule);

    QTextCharFormat comment_fmt;
    comment_fmt.setForeground(Theme::color(QStringLiteral("#6e7781")));
    comment_fmt.setFontItalic(true);
    Rule slash_comment;
    slash_comment.pattern = QRegularExpression(QStringLiteral("//[^\\n]*"));
    slash_comment.format = comment_fmt;
    m_rules.append(slash_comment);
    Rule hash_comment;
    hash_comment.pattern = QRegularExpression(QStringLiteral("(?:^|\\s)#[^\\n]*"));
    hash_comment.format = comment_fmt;
    m_rules.append(hash_comment);
    m_comment_start = QRegularExpression(QStringLiteral("/\\*"));
    m_comment_end = QRegularExpression(QStringLiteral("\\*/"));
}

/**
 * @brief       判断文本块是否为 Markdown 代码块
 *
 * @param[in]   {block} const QTextBlock& 消息内容块
 * @return      判断结果
 * @doxygen_sig_fp 8d468541472178f2
 */
bool MarkdownHighlighter::is_code_block(const QTextBlock &block)
{
    const QTextCharFormat cf = block.charFormat();
    if (cf.font().fixedPitch())
        return true;
    const QStringList families = cf.fontFamilies().toStringList();
    for (const QString &f : families) {
        const QString low = f.toLower();
        if (low.contains(QStringLiteral("mono")) || low.contains(QStringLiteral("courier"))
            || low.contains(QStringLiteral("consolas")) || low.contains(QStringLiteral("menlo")))
            return true;
    }
    return false;
}

/**
 * @brief       高亮 Markdown 代码块
 *
 * @param[in]   {text} const QString& 文本内容
 * @return      none
 * @doxygen_sig_fp 70d98f911844b69b
 */
void MarkdownHighlighter::highlightBlock(const QString &text)
{
    if (!is_code_block(currentBlock()))
        return;

    setCurrentBlockState(0);

    int start_index = 0;
    if (previousBlockState() != 1) {
        const QRegularExpressionMatch sm = m_comment_start.match(text);
        start_index = sm.hasMatch() ? sm.capturedStart() : -1;
    }

    while (start_index >= 0) {
        const QRegularExpressionMatch em = m_comment_end.match(text, start_index);
        int comment_length;
        if (!em.hasMatch()) {
            setCurrentBlockState(1);
            comment_length = text.length() - start_index;
        } else {
            comment_length = em.capturedEnd() - start_index;
        }
        QTextCharFormat comment_fmt;
        comment_fmt.setForeground(Theme::color(QStringLiteral("#6e7781")));
        comment_fmt.setFontItalic(true);
        setFormat(start_index, comment_length, comment_fmt);
        start_index = em.hasMatch() ? em.capturedEnd() : -1;
    }

    if (currentBlockState() == 1)
        return;

    for (const Rule &rule : m_rules) {
        auto it = rule.pattern.globalMatch(text);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            // 被块注释覆盖的部分不重复着色（简单处理：跳过已标记为注释的样式，通过格式比较无法直接读取，直接应用）
            if (m.hasCaptured(0))
                setFormat(m.capturedStart(0), m.capturedLength(0), rule.format);
        }
    }
}