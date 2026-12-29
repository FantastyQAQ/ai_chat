/**
 * @file        update_notes_dialog.cpp
 * @brief       更新说明窗口实现：读取资源里的更新记录并做极简 Markdown 渲染
 * @author      lch
 * @version     1.0
 * @date        20261223
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261223    <td>1.0       <td>lch       <td>创建：参考现有 Qt 工程接入更新说明窗口
 * </table>
 *
 * 内容来源为编译进 Qt 资源的 docs/README.zh_CN.md，修改记录后需重新构建。
 */
#include "update_notes_dialog.h"

#include "theme.h"

#include <QFile>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QStringList>
#include <QTextBrowser>
#include <QTextCursor>
#include <QVBoxLayout>

namespace {

// 更新记录展示用固定色值（与主界面强调蓝同族）
const char *kTitleColor = "#1a56a0"; ///< 章节标题色
const char *kKeyColor   = "#2b6cb0"; ///< 行内代码色

/**
 * @brief       把反引号行内代码与 **粗体** 转为 HTML 片段
 *
 * @param[in]   {escapedLine} const QString& 已做 HTML 转义的文本
 * @return      转换后的 HTML 文本
 * @details     入参必须已转义，避免 README 内容中的尖括号被当作标签解析
 * @doxygen_sig_fp 1cb0a71f4f11ab11
 */
QString convert_inline(const QString &escapedLine)
{
    static const QRegularExpression reCode(QStringLiteral("`([^`]*)`"));
    static const QRegularExpression reBold(QStringLiteral("\\*\\*([^*]+)\\*\\*"));

    // 替换串中的 \\1 表示正则第一个捕获组（反引号或粗体里的内容）。
    const QString codeOpen = QStringLiteral(
                                 "<span style=\"font-family:Consolas,'Courier New',monospace; color:")
                             + QString::fromLatin1(kKeyColor)
                             + QStringLiteral(";\">");
    const QString codeReplacement = codeOpen + QStringLiteral("\\1</span>");

    QString result = escapedLine;
    result.replace(reCode, codeReplacement);
    result.replace(reBold, QStringLiteral("<b>\\1</b>"));
    return result;
}

} // namespace

/**
 * @brief       构造更新说明窗口并加载更新记录
 *
 * @param[in]   {parent} QWidget* 父窗口（主窗口）
 * @return      none（构造/析构函数，无返回值）
 * @details     非模态独立窗口，随父窗口销毁；读取失败时显示提示文本
 * @doxygen_sig_fp e2b3e5e74db5f0fc
 */
UpdateNotesDialog::UpdateNotesDialog(QWidget *parent)
    : QWidget(parent, Qt::Window), m_browser(nullptr)
{
    setWindowTitle(QStringLiteral("更新说明"));
    setWindowIcon(QIcon(QStringLiteral(":/icon/app_256.ico")));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    // 顶部标题：与「关于」对话框的大标题保持一致的观感
    auto *title = new QLabel(QStringLiteral("更新记录"), this);
    title->setAlignment(Qt::AlignCenter);
    QFont titleFont = title->font();
    titleFont.setPointSize(16);
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    // 正文：只读浏览器，占据窗口剩余空间，可滚动查看全部更新条目
    m_browser = new QTextBrowser(this);
    m_browser->setOpenExternalLinks(false);
    m_browser->setStyleSheet(QStringLiteral(
        "QTextBrowser { background: #ffffff; border: 1px solid #d7dee8;"
        " border-radius: 4px; padding: 8px; color: #536174; }"));

    const QString notes = load_update_notes();
    if (notes.isEmpty()) {
        m_browser->setPlainText(QStringLiteral("未找到更新记录"));
    } else {
        m_browser->setHtml(Theme::adapt(convert_notes_to_html(notes)));
        // setHtml 后光标可能停在文末，导致首次打开就滚到底部；显式回到开头
        m_browser->moveCursor(QTextCursor::Start);
    }
    layout->addWidget(m_browser, 1);
    if (!notes.isEmpty()) {
        connect(Theme::notifier(), &ThemeNotifier::changed, this, [this, notes]() {
            m_browser->setHtml(Theme::adapt(convert_notes_to_html(notes)));
            m_browser->moveCursor(QTextCursor::Start);
        });
    }

    // 底部「关闭」按钮：靠右放置
    auto *closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    closeBtn->setMinimumWidth(110);
    closeBtn->setMinimumHeight(34);
    closeBtn->setCursor(Qt::PointingHandCursor);
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::close);

    auto *btnLayout = new QHBoxLayout();
    btnLayout->addStretch(1);
    btnLayout->addWidget(closeBtn);
    layout->addLayout(btnLayout);

    resize(640, 600);
    setMinimumSize(520, 400);
}

/**
 * @brief       读取资源中的 README 并截取更新记录章节
 *
 * @return      更新记录 Markdown 原文，未找到时为空串
 * @details     从「更新记录」标题行之后截取到文件末尾；标题层级不限
 * @doxygen_sig_fp 719826ea0220f562
 */
QString UpdateNotesDialog::load_update_notes()
{
    QFile file(QStringLiteral(":/docs/README.zh_CN.md"));
    if (!file.open(QIODevice::ReadOnly))
        return QString();

    // README 源文件统一为 UTF-8，直接按 UTF-8 解码
    const QString text = QString::fromUtf8(file.readAll());
    file.close();

    const QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (!trimmed.startsWith(QLatin1Char('#')))
            continue;

        // 去掉行首所有 #，只比较标题文字，兼容 # / ## 等不同层级
        QString title = trimmed;
        while (title.startsWith(QLatin1Char('#')))
            title.remove(0, 1);
        if (title.trimmed() != QStringLiteral("更新记录"))
            continue;

        // 标题行本身由窗口顶部标题承担，这里只取后续条目
        if (i + 1 >= lines.size())
            return QString();
        return lines.mid(i + 1).join(QLatin1Char('\n'));
    }

    return QString();
}

/**
 * @brief       把更新记录 Markdown 片段转为简单 HTML
 *
 * @param[in]   {markdown} const QString& 更新记录原始 Markdown 文本
 * @return      QTextBrowser 可显示的 HTML 文本
 * @details     仅处理标题行、列表条目和行内代码/粗体，其余内容按普通段落原样输出
 * @doxygen_sig_fp a5c0b4712803cfa7
 */
QString UpdateNotesDialog::convert_notes_to_html(const QString &markdown)
{
    // 编号条目：以「数字.」开头的行，例如「1. 新增 ...」
    static const QRegularExpression reNumbered(QStringLiteral("^\\d+\\."));

    QString html;
    // 顶部标题由窗口标签显示，正文不再重复 README 的「更新记录」标题行
    const QStringList lines = markdown.split(QLatin1Char('\n'));
    for (const QString &rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty())
            continue;

        if (line.startsWith(QLatin1Char('#'))) {
            // 标题行：去掉行首所有 # 与其后空白，统一按二级标题渲染
            QString text = line;
            while (text.startsWith(QLatin1Char('#')))
                text.remove(0, 1);
            text = text.trimmed();
            html += QStringLiteral("<h4 style=\"color:") + QString::fromLatin1(kTitleColor)
                    + QStringLiteral(";\">") + convert_inline(text.toHtmlEscaped())
                    + QStringLiteral("</h4>");
            continue;
        }

        // 无序列表条目：以「- 」「* 」或「• 」开头，渲染为缩进的圆点段落
        if (line.startsWith(QStringLiteral("- ")) || line.startsWith(QStringLiteral("* "))
            || line.startsWith(QStringLiteral("• "))) {
            const QString body = convert_inline(line.mid(1).trimmed().toHtmlEscaped());
            html += QStringLiteral("<p style=\"margin-left:18px;\">• ") + body
                    + QStringLiteral("</p>");
            continue;
        }

        // 普通行与编号条目都保留原文，编号条目额外左缩进以便区分层级
        const QString body = convert_inline(line.toHtmlEscaped());
        if (reNumbered.match(line).hasMatch()) {
            html += QStringLiteral("<p style=\"margin-left:18px;\">") + body
                    + QStringLiteral("</p>");
        } else {
            html += QStringLiteral("<p>") + body + QStringLiteral("</p>");
        }
    }

    return html;
}
