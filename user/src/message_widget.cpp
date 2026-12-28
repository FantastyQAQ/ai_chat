/**
 * @file        message_widget.cpp
 * @brief       单条消息控件实现：用户气泡与助手消息渲染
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
#include "message_widget.h"

#include "markdown_highlighter.h"

#include <QColor>
#include <QDesktopServices>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLayoutItem>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QTextFrame>
#include <QTextList>
#include <QTextTable>
#include <QTextTableFormat>
#include <QTimer>
#include <QUrl>

namespace {

/**
 * @brief       从工具输入对象中取字符串参数
 *
 * @param[in]   {input} const QJsonObject& 工具输入对象
 * @param[in]   {keys} const QStringList& 候选键列表
 * @return      字符串结果
 * @doxygen_sig_fp f98d2b756f9e4d3b
 */
QString input_value(const QJsonObject &input, const QStringList &keys)
{
    for (const QString &k : keys) {
        const QJsonValue v = input.value(k);
        if (v.isString() && !v.toString().isEmpty())
            return v.toString();
        if (v.isArray()) {
            const QJsonArray arr = v.toArray();
            if (!arr.isEmpty() && arr.first().isString())
                return arr.first().toString();
        }
    }
    return QString();
}

/**
 * @brief       将工具输入压缩为单行文本
 *
 * @param[in]   {input} const QJsonObject& 工具输入对象
 * @return      字符串结果
 * @doxygen_sig_fp e6a3ed180999e328
 */
QString compact_input(const QJsonObject &input)
{
    if (input.isEmpty())
        return QString();
    QString s = QString::fromUtf8(QJsonDocument(input).toJson(QJsonDocument::Compact));
    if (s.size() > 120)
        s = s.left(117) + QStringLiteral("...");
    return s;
}

/**
 * @brief       从 URL 中提取主机名
 *
 * @param[in]   {url} const QString& 请求地址
 * @return      字符串结果
 * @doxygen_sig_fp 34d7843b15094959
 */
QString host_of(const QString &url)
{
    const QUrl u(url);
    return u.host();
}

/**
 * @brief       创建折叠区域的标题按钮
 *
 * @param[in]   {parent} QWidget* 父对象
 * @param[in]   {name} const QString& 对象名
 * @return      按钮指针
 * @doxygen_sig_fp fbc91f7e98af3ef6
 */
QToolButton *create_fold_toggle(QWidget *parent, const QString &name)
{
    QToolButton *toggle = new QToolButton(parent);
    toggle->setObjectName(name);
    toggle->setCheckable(true);
    toggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle->setAutoRaise(true);
    toggle->setCursor(Qt::PointingHandCursor);
    toggle->setStyleSheet(QStringLiteral("QToolButton{color:#57606a;border:none;padding:2px 0;font-size:13px;}"));
    toggle->setVisible(false);
    return toggle;
}

/**
 * @brief       清理链接目标中的尖括号字符
 *
 * @param[in]   {url} const QString& 原始 URL 字符串
 * @return      移除尖括号后的 URL
 * @doxygen_sig_fp 171b313f7118e629
 */
QString clean_link_url(const QString &url)
{
    // 用 <...> 包裹链接目标时 URL 内不能再出现尖括号，移除防止闭合后链接被截断
    QString cleaned = url;
    cleaned.remove(QLatin1Char('<'));
    cleaned.remove(QLatin1Char('>'));
    return cleaned;
}

/**
 * @brief       把非代码文本段中的引用标记替换为链接
 *
 * @param[in]   {segment} const QString& 非围栏代码段文本
 * @param[in]   {citations} const QVector<llm::Citation>& 引用来源列表
 * @return      替换后的 Markdown 文本
 * @doxygen_sig_fp cde39cd9d87ae555
 */
QString replace_citation_tokens(const QString &segment, const QVector<llm::Citation> &citations)
{
    // 同时匹配行内代码 `...`：命中代码跨度时原样保留，避免替换代码字面量中的 [citation:N]
    static const QRegularExpression re(QStringLiteral("`[^`\\n]*`|\\[citation:(\\d+)\\]"));
    QString replaced;
    int last = 0;
    auto it = re.globalMatch(segment);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        replaced += segment.mid(last, m.capturedStart() - last);
        const int n = m.captured(1).toInt();
        if (!m.captured(1).isEmpty() && n >= 1 && n <= citations.size()
            && !citations.at(n - 1).url.isEmpty()) {
            // 用 <...> 包裹 URL（CommonMark 标准写法），支持 URL 内含括号；on_content_anchor_clicked 已处理 http/https
            replaced += QStringLiteral("[%1](<%2>)").arg(n).arg(clean_link_url(citations.at(n - 1).url));
        } else {
            replaced += m.captured(0);
        }
        last = m.capturedEnd();
    }
    replaced += segment.mid(last);
    return replaced;
}

/**
 * @brief       判断字符格式是否为行内代码（等宽字体）
 *
 * @param[in]   {cf} const QTextCharFormat& 字符格式
 * @return      判断结果
 * @doxygen_sig_fp 42823123da27b737
 */
bool is_inline_code_format(const QTextCharFormat &cf)
{
    for (const QString &f : cf.fontFamilies().toStringList()) {
        const QString low = f.toLower();
        if (low.contains(QStringLiteral("courier")) || low.contains(QStringLiteral("consolas")))
            return true;
    }
    return false;
}

/**
 * @brief       对文档区间合并字符格式
 *
 * @param[in]   {doc} QTextDocument* 文档对象
 * @param[in]   {pos} int 起始位置
 * @param[in]   {len} int 长度
 * @param[in]   {fmt} const QTextCharFormat& 字符格式
 * @return      none
 * @doxygen_sig_fp 375c2099b37a49c7
 */
void merge_range_format(QTextDocument *doc, int pos, int len, const QTextCharFormat &fmt)
{
    if (len <= 0)
        return;
    QTextCursor cursor(doc);
    cursor.setPosition(pos);
    cursor.setPosition(pos + len, QTextCursor::KeepAnchor);
    cursor.mergeCharFormat(fmt);
}

/**
 * @brief       设置表格外观：去竖线、表头底色、单元格留白与底部分隔线
 *
 * @param[in]   {table} QTextTable* 表格对象
 * @return      none
 * @doxygen_sig_fp 8a02083ec9497c5b
 */
void style_table(QTextTable *table)
{
    QTextTableFormat tf = table->format();
    tf.setCellPadding(8);
    tf.setCellSpacing(0);
    tf.setBorderCollapse(true);
    tf.setBorder(0);
    tf.setTopMargin(12);
    tf.setBottomMargin(12);
    table->setFormat(tf);

    const int rows = table->rows();
    const int cols = table->columns();
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            QTextTableCell cell = table->cellAt(r, c);
            QTextTableCellFormat tcf = cell.format().toTableCellFormat();
            tcf.setBottomBorder(1);
            tcf.setBottomBorderStyle(QTextFrameFormat::BorderStyle_Solid);
            tcf.setBottomBorderBrush(QColor(QStringLiteral("#d0d7de")));
            tcf.setLeftPadding(10);
            tcf.setRightPadding(10);
            tcf.setTopPadding(7);
            tcf.setBottomPadding(7);
            if (r == 0)
                tcf.setBackground(QColor(QStringLiteral("#f6f8fa")));
            cell.setFormat(tcf);
        }
    }
}

/**
 * @brief       统一调整 Markdown 正文排版：标题、行高、段落间距、代码块、行内代码、引用
 *
 * @param[in]   {doc} QTextDocument* 文档对象
 * @return      none
 * @doxygen_sig_fp 90cd68829cd1b6ad
 */
void style_content_document(QTextDocument *doc)
{
    if (!doc)
        return;

    // 表格
    QList<QTextTable *> tables;
    QList<QTextFrame *> stack;
    for (QTextFrame *f : doc->rootFrame()->childFrames())
        stack.append(f);
    while (!stack.isEmpty()) {
        QTextFrame *frame = stack.takeLast();
        if (QTextTable *table = qobject_cast<QTextTable *>(frame)) {
            tables.append(table);
            for (QTextFrame *child : table->childFrames())
                stack.append(child);
        }
    }
    for (QTextTable *table : tables)
        style_table(table);

    QVector<QTextBlock> blocks;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
        blocks.append(b);

    const QString base_family = QStringLiteral("Microsoft YaHei UI");
    const QString code_family = QStringLiteral("Consolas");

    int i = 0;
    while (i < blocks.size()) {
        QTextBlock b = blocks.at(i);
        if (MarkdownHighlighter::is_code_block(b)) {
            // 连续的代码块行合并成一个浅灰面板
            int j = i;
            while (j + 1 < blocks.size() && MarkdownHighlighter::is_code_block(blocks.at(j + 1))
                   && blocks.at(j + 1).textList() == nullptr)
                ++j;
            for (int k = i; k <= j; ++k) {
                QTextBlock cb = blocks.at(k);
                QTextBlockFormat bf = cb.blockFormat();
                bf.setBackground(QColor(QStringLiteral("#f6f8fa")));
                bf.setTopMargin(k == i ? 12 : 0);
                bf.setBottomMargin(k == j ? 12 : 0);
                bf.setLeftMargin(14);
                bf.setRightMargin(14);
                QTextCursor cursor(cb);
                cursor.setBlockFormat(bf);
                cursor.select(QTextCursor::BlockUnderCursor);
                QTextCharFormat cf;
                cf.setFontFamilies(QStringList() << code_family << QStringLiteral("Cascadia Mono")
                                                 << QStringLiteral("Courier New"));
                cf.setProperty(QTextFormat::FontPixelSize, 13);
                cursor.mergeCharFormat(cf);
            }
            i = j + 1;
            continue;
        }
        ++i;

        QTextBlockFormat bf = b.blockFormat();
        QTextCursor cursor(b);
        if (qobject_cast<QTextTable *>(doc->frameAt(b.position()))) {
            bf.setTopMargin(2);
            bf.setBottomMargin(2);
            bf.setLineHeight(150, QTextBlockFormat::ProportionalHeight);
            cursor.setBlockFormat(bf);
            continue;
        }

        if (bf.hasProperty(QTextFormat::BlockTrailingHorizontalRulerWidth)) {
            bf.setTopMargin(16);
            bf.setBottomMargin(16);
            cursor.setBlockFormat(bf);
            continue;
        }

        const int heading = bf.headingLevel();
        if (heading > 0) {
            const int px = heading == 1 ? 24 : heading == 2 ? 21 : heading == 3 ? 18 : 16;
            bf.setTopMargin(heading <= 2 ? 20 : 16);
            bf.setBottomMargin(heading <= 2 ? 10 : 8);
            bf.setLineHeight(140, QTextBlockFormat::ProportionalHeight);
            cursor.setBlockFormat(bf);
            cursor.select(QTextCursor::BlockUnderCursor);
            QTextCharFormat cf;
            cf.setFontFamilies(QStringList() << base_family);
            cf.setProperty(QTextFormat::FontPixelSize, px);
            cf.setFontWeight(QFont::Bold);
            cursor.mergeCharFormat(cf);
            continue;
        }

        const bool quote = bf.intProperty(QTextFormat::BlockQuoteLevel) > 0;
        const bool in_list = b.textList() != nullptr;
        bf.setLineHeight(165, QTextBlockFormat::ProportionalHeight);
        bf.setTopMargin(in_list ? 4 : 8);
        bf.setBottomMargin(in_list ? 4 : 8);
        if (quote) {
            bf.setLeftMargin(14);
            bf.setRightMargin(0);
        }
        cursor.setBlockFormat(bf);

        QVector<QPair<int, int>> code_ranges;
        QVector<QPair<int, int>> quote_ranges;
        for (auto it = b.begin(); it != b.end(); ++it) {
            const QTextFragment fr = it.fragment();
            if (is_inline_code_format(fr.charFormat()))
                code_ranges.append({fr.position(), fr.length()});
            if (quote)
                quote_ranges.append({fr.position(), fr.length()});
        }
        if (!quote_ranges.isEmpty() || !code_ranges.isEmpty()) {
            if (quote) {
                QTextCharFormat qcf;
                qcf.setForeground(QColor(QStringLiteral("#57606a")));
                for (const auto &r : quote_ranges)
                    merge_range_format(doc, r.first, r.second, qcf);
            }
            QTextCharFormat ccf;
            ccf.setFontFamilies(QStringList() << code_family);
            ccf.setProperty(QTextFormat::FontPixelSize, 14);
            ccf.setBackground(QColor(QStringLiteral("#eef1f4")));
            for (const auto &r : code_ranges)
                merge_range_format(doc, r.first, r.second, ccf);
        }
    }
}

/**
 * @brief       统一设置纯文本视图的行高
 *
 * @param[in]   {doc} QTextDocument* 文档对象
 * @param[in]   {percent} int 行高百分比
 * @return      none
 * @doxygen_sig_fp 22122b75fb3134bf
 */
void apply_plain_line_height(QTextDocument *doc, int percent)
{
    if (!doc)
        return;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        QTextBlockFormat bf = b.blockFormat();
        bf.setLineHeight(percent, QTextBlockFormat::ProportionalHeight);
        QTextCursor cursor(b);
        cursor.setBlockFormat(bf);
    }
}

} // namespace

/**
 * @brief       构造单条消息控件
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 527200ea580a5d71
 */
MessageWidget::MessageWidget(QWidget *parent)
    : QWidget(parent)
{
    m_root = new QVBoxLayout(this);
    m_root->setContentsMargins(0, 0, 0, 0);
    m_root->setSpacing(0);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
}

/**
 * @brief       格式化大小
 *
 * @param[in]   {bytes} qint64 数值参数
 * @return      字符串结果
 * @doxygen_sig_fp 1ac0ab55a737fac6
 */
QString MessageWidget::format_size(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024LL * 1024LL)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
}

/**
 * @brief       从消息块收集来源列表
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      结果
 * @doxygen_sig_fp ca91eecf9df738d4
 */
QVector<llm::SourceItem> MessageWidget::collect_sources(const llm::Message &message)
{
    QVector<llm::SourceItem> sources;
    auto has_url = [&sources](const QString &url) {
        for (const auto &s : sources) {
            if (s.url == url)
                return true;
        }
        return false;
    };
    auto add_source = [&](const llm::SourceItem &item) {
        if (item.url.trimmed().isEmpty())
            return;
        if (has_url(item.url)) {
            for (auto &s : sources) {
                if (s.url == item.url) {
                    if (s.title.isEmpty()) s.title = item.title;
                    if (s.snippet.isEmpty()) s.snippet = item.snippet;
                    if (s.siteName.isEmpty()) s.siteName = item.siteName;
                    if (s.pageAge.isEmpty()) s.pageAge = item.pageAge;
                }
            }
            return;
        }
        sources.append(item);
    };

    for (const auto &b : message.blocks) {
        if (b.type == QLatin1String("web_search_tool_result")) {
            for (const auto &r : b.results) {
                llm::SourceItem item;
                item.title = r.title;
                item.url = r.url;
                item.snippet = r.snippet;
                item.siteName = r.siteName.isEmpty() ? host_of(r.url) : r.siteName;
                item.pageAge = r.pageAge;
                add_source(item);
            }
        } else if (b.type == QLatin1String("text")) {
            for (const auto &c : b.citations) {
                llm::SourceItem item;
                item.title = c.title;
                item.url = c.url;
                item.snippet = c.snippet.isEmpty() ? c.citedText : c.snippet;
                item.siteName = c.siteName.isEmpty() ? host_of(c.url) : c.siteName;
                item.pageAge = c.pageAge;
                add_source(item);
            }
        } else if (b.type == QLatin1String("web_fetch_tool_result") && !b.isError) {
            llm::SourceItem item;
            item.title = b.fetch.title;
            item.url = b.fetch.url;
            item.snippet = b.fetch.publishedAt;
            item.siteName = host_of(b.fetch.url);
            item.pageAge = b.fetch.publishedAt;
            add_source(item);
        }
    }
    return sources;
}

/**
 * @brief       清空消息控件
 *
 * @return      none
 * @doxygen_sig_fp 3322fbbe1c1ee948
 */
void MessageWidget::clear_widget()
{
    if (m_highlighter) {
        delete m_highlighter;
        m_highlighter = nullptr;
    }
    while (QLayoutItem *item = m_root->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    m_thinking_toggle = nullptr;
    m_process_body = nullptr;
    m_thinking_view = nullptr;
    m_tool_container = nullptr;
    m_tool_layout = nullptr;
    m_content = nullptr;
    m_sources_toggle = nullptr;
    m_sources_view = nullptr;
    m_error_bar = nullptr;
    m_error_label = nullptr;
    m_retry_button = nullptr;
    m_meta_label = nullptr;
    // 控件子部件即将重建，清空内容缓存保证下次一定重新写入
    m_last_thinking_text.clear();
    m_last_markdown.clear();
}

/**
 * @brief       设置单条消息数据
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      none
 * @doxygen_sig_fp 090a22dab3bc65b2
 */
void MessageWidget::set_message(const llm::Message &message)
{
    m_message = message;
    if (!m_built || m_role != message.role) {
        clear_widget();
        m_role = message.role;
        m_built = true;
        if (message.role == QLatin1String("user"))
            build_user(message);
        else
            build_assistant();
    }
    if (message.role == QLatin1String("user"))
        return; // 用户消息内容不随流式更新
    update_assistant(message);
}

/**
 * @brief       构建用户消息参数
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      none
 * @doxygen_sig_fp c00d31e78eaffaa3
 */
void MessageWidget::build_user(const llm::Message &message)
{
    QWidget *row = new QWidget(this);
    QHBoxLayout *row_layout = new QHBoxLayout(row);
    row_layout->setContentsMargins(0, 0, 0, 0);
    row_layout->addStretch(1);

    QFrame *bubble = new QFrame(row);
    bubble->setObjectName(QStringLiteral("userBubble"));
    bubble->setMaximumWidth(760);
    QVBoxLayout *bl = new QVBoxLayout(bubble);
    bl->setContentsMargins(14, 10, 14, 10);
    bl->setSpacing(6);

    if (!message.text.isEmpty()) {
        QLabel *label = new QLabel(message.text, bubble);
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setStyleSheet(QStringLiteral("color:#1f2328; font-size:14px;"));
        bl->addWidget(label);
    }

    for (const auto &a : message.attachments) {
        QWidget *att_row = new QWidget(bubble);
        QHBoxLayout *al = new QHBoxLayout(att_row);
        al->setContentsMargins(0, 0, 0, 0);
        al->setSpacing(8);
        if (a.isImage && !a.localPath.isEmpty()) {
            QPixmap pix(a.localPath);
            if (!pix.isNull()) {
                QLabel *thumb = new QLabel(att_row);
                thumb->setPixmap(pix.scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
                thumb->setFixedSize(72, 72);
                thumb->setAlignment(Qt::AlignCenter);
                thumb->setStyleSheet(QStringLiteral("background:#ffffff; border:1px solid #d0d7de; border-radius:4px;"));
                al->addWidget(thumb);
            }
        }
        QLabel *name = new QLabel(QStringLiteral("%1  (%2)").arg(a.name, format_size(a.size)), att_row);
        name->setStyleSheet(QStringLiteral("color:#57606a; font-size:12px;"));
        name->setTextInteractionFlags(Qt::TextSelectableByMouse);
        al->addWidget(name);
        al->addStretch(1);
        bl->addWidget(att_row);
    }

    row_layout->addWidget(bubble);
    m_root->addWidget(row);
}

/**
 * @brief       构建助手消息参数
 *
 * @return      none
 * @doxygen_sig_fp ae34c4303dda207a
 */
void MessageWidget::build_assistant()
{
    QWidget *frame = new QWidget(this);
    frame->setObjectName(QStringLiteral("assistantFrame"));
    QVBoxLayout *fl = new QVBoxLayout(frame);
    fl->setContentsMargins(0, 0, 0, 0);
    fl->setSpacing(8);

    // 思考与工具步骤共用一个折叠块
    m_thinking_toggle = create_fold_toggle(frame, QStringLiteral("thinkingToggle"));
    m_thinking_toggle->setChecked(m_thinking_expanded);
    connect(m_thinking_toggle, &QToolButton::toggled, this, &MessageWidget::on_thinking_toggled);
    fl->addWidget(m_thinking_toggle);

    m_process_body = new QWidget(frame);
    m_process_body->setVisible(false);
    QVBoxLayout *pl = new QVBoxLayout(m_process_body);
    pl->setContentsMargins(0, 0, 0, 0);
    pl->setSpacing(6);
    fl->addWidget(m_process_body);

    m_thinking_view = new QTextBrowser(m_process_body);
    m_thinking_view->setObjectName(QStringLiteral("thinkingView"));
    m_thinking_view->setReadOnly(true);
    m_thinking_view->setFrameShape(QFrame::NoFrame);
    m_thinking_view->setMaximumHeight(200);
    m_thinking_view->setStyleSheet(QStringLiteral(
        "QTextBrowser{background:#f6f8fa;color:#57606a;border-left:3px solid #d0d7de;"
        "padding:8px 10px;font-size:13px;}"));
    {
        QFont thinking_font(QStringLiteral("Microsoft YaHei UI"));
        thinking_font.setPixelSize(13);
        m_thinking_view->document()->setDefaultFont(thinking_font);
    }
    m_thinking_view->setVisible(false);
    pl->addWidget(m_thinking_view);

    // 工具步骤时间线
    m_tool_container = new QWidget(m_process_body);
    m_tool_layout = new QVBoxLayout(m_tool_container);
    m_tool_layout->setContentsMargins(0, 0, 0, 0);
    m_tool_layout->setSpacing(6);
    m_tool_container->setVisible(false);
    pl->addWidget(m_tool_container);

    // 正文
    m_content = new QTextBrowser(frame);
    m_content->setObjectName(QStringLiteral("messageContent"));
    m_content->setFrameShape(QFrame::NoFrame);
    m_content->setReadOnly(true);
    m_content->setOpenLinks(false);
    m_content->setOpenExternalLinks(false);
    m_content->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_content->setStyleSheet(QStringLiteral(
        "QTextBrowser{background:transparent;border:none;color:#1f2328;}"));
    {
        QFont content_font(QStringLiteral("Microsoft YaHei UI"));
        content_font.setPixelSize(15);
        m_content->setFont(content_font);
        m_content->document()->setDefaultFont(content_font);
    }
    m_content->document()->setDocumentMargin(2);
    connect(m_content, &QTextBrowser::anchorClicked, this, &MessageWidget::on_content_anchor_clicked);
    m_highlighter = new MarkdownHighlighter(m_content->document());
    fl->addWidget(m_content);

    // 来源折叠块与来源卡片
    m_sources_toggle = create_fold_toggle(frame, QStringLiteral("sourcesToggle"));
    m_sources_toggle->setChecked(m_sources_expanded);
    connect(m_sources_toggle, &QToolButton::toggled, this, &MessageWidget::on_sources_toggled);
    fl->addWidget(m_sources_toggle);

    m_sources_view = new QTextBrowser(frame);
    m_sources_view->setObjectName(QStringLiteral("sourcesView"));
    m_sources_view->setFrameShape(QFrame::NoFrame);
    m_sources_view->setReadOnly(true);
    m_sources_view->setOpenLinks(false);
    m_sources_view->setOpenExternalLinks(false);
    m_sources_view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sources_view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_sources_view->setStyleSheet(QStringLiteral("QTextBrowser{background:transparent;border:none;}"));
    m_sources_view->document()->setDocumentMargin(2);
    connect(m_sources_view, &QTextBrowser::anchorClicked, this, &MessageWidget::on_sources_anchor_clicked);
    m_sources_view->setVisible(false);
    fl->addWidget(m_sources_view);

    // 错误条
    m_error_bar = new QWidget(frame);
    QHBoxLayout *eb = new QHBoxLayout(m_error_bar);
    eb->setContentsMargins(8, 6, 8, 6);
    eb->setSpacing(8);
    m_error_bar->setStyleSheet(QStringLiteral("QWidget#errorBar{background:#ffebe9;border:1px solid #ff8182;border-radius:6px;}"));
    m_error_bar->setObjectName(QStringLiteral("errorBar"));
    m_error_label = new QLabel(m_error_bar);
    m_error_label->setWordWrap(true);
    m_error_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_error_label->setStyleSheet(QStringLiteral("color:#a40e26;font-size:13px;border:none;"));
    m_retry_button = new QPushButton(QStringLiteral("重试"), m_error_bar);
    m_retry_button->setCursor(Qt::PointingHandCursor);
    m_retry_button->setStyleSheet(QStringLiteral(
        "QPushButton{background:#ffffff;border:1px solid #cf222e;color:#cf222e;border-radius:4px;padding:3px 10px;}"
        "QPushButton:hover{background:#cf222e;color:#ffffff;}"));
    connect(m_retry_button, &QPushButton::clicked, this, [this]() { emit retry_requested(m_index); });
    eb->addWidget(m_error_label, 1);
    eb->addWidget(m_retry_button);
    m_error_bar->setVisible(false);
    fl->addWidget(m_error_bar);

    m_meta_label = new QLabel(frame);
    m_meta_label->setStyleSheet(QStringLiteral("color:#8c959f;font-size:11px;"));
    m_meta_label->setVisible(false);
    fl->addWidget(m_meta_label);

    m_root->addWidget(frame);
}

/**
 * @brief       刷新助手消息控件展示
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      none
 * @doxygen_sig_fp 52b422a53117fb85
 */
void MessageWidget::update_assistant(const llm::Message &message)
{
    if (!m_content)
        return;

    // 思考块
    QString thinking;
    QString thinking_sig;
    for (const auto &b : message.blocks) {
        if (b.type == QLatin1String("thinking")) {
            thinking += b.text;
            thinking_sig += b.signature;
        }
    }
    Q_UNUSED(thinking_sig);
    const bool has_thinking = !thinking.trimmed().isEmpty();
    const bool streaming = (message.status == QLatin1String("streaming"));
    const int tool_count = update_tools(message);

    // 思考与工具步骤共用折叠块，有内容时才显示标题
    m_has_process = has_thinking || tool_count > 0;
    m_thinking_toggle->setVisible(m_has_process);
    m_thinking_toggle->setArrowType(m_thinking_expanded ? Qt::DownArrow : Qt::RightArrow);
    if (has_thinking) {
        m_thinking_toggle->setText(streaming ? QStringLiteral("思考中…") : QStringLiteral("已深度思考"));
    } else {
        m_thinking_toggle->setText(streaming ? QStringLiteral("处理中…")
                                             : QStringLiteral("已调用 %1 个工具").arg(tool_count));
    }
    // 思考文本未变化时跳过 setPlainText，避免流式刷新频繁重置滚动条与选区
    if (thinking != m_last_thinking_text) {
        m_last_thinking_text = thinking;
        QScrollBar *bar = m_thinking_view->verticalScrollBar();
        const bool stick_bottom = !bar || (bar->maximum() - bar->value() <= 40);
        const int old_value = bar ? bar->value() : 0;
        m_thinking_view->setPlainText(thinking);
        apply_plain_line_height(m_thinking_view->document(), 165);
        // 用户上翻阅读思考过程（距底部超过 40px）时恢复原位置，贴底时保持贴底
        if (bar)
            bar->setValue(stick_bottom ? bar->maximum() : old_value);
    }
    m_thinking_view->setVisible(has_thinking);
    m_process_body->setVisible(m_has_process && m_thinking_expanded);

    update_sources(collect_sources(message));
    update_error(message);

    // 正文 Markdown：内容未变化时跳过重排，需要重排时保护用户阅读位置
    const QString md = build_display_markdown(message);
    if (md != m_last_markdown) {
        m_last_markdown = md;
        QScrollBar *bar = m_content->verticalScrollBar();
        const bool stick_bottom = !bar || (bar->maximum() - bar->value() <= 40);
        const int old_value = bar ? bar->value() : 0;
        m_content->setMarkdown(md);
        style_content_document(m_content->document());
        if (bar && !stick_bottom)
            bar->setValue(old_value);
    }

    // 元信息 / 状态
    QStringList meta;
    if (message.status == QLatin1String("streaming")) {
        meta << QStringLiteral("正在生成…");
    } else if (message.status == QLatin1String("stopped")) {
        meta << QStringLiteral("已停止生成");
    }
    if (message.usage.inputTokens > 0 || message.usage.outputTokens > 0) {
        meta << QStringLiteral("输入 %1 / 输出 %2 tokens")
                    .arg(message.usage.inputTokens)
                    .arg(message.usage.outputTokens);
    }
    m_meta_label->setText(meta.join(QStringLiteral(" · ")));
    m_meta_label->setVisible(!meta.isEmpty());

    QTimer::singleShot(0, this, [this]() { adjust_heights(); });
}

/**
 * @brief       从消息块构建展示用 Markdown
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      字符串结果
 * @doxygen_sig_fp 45feeb484c916830
 */
QString MessageWidget::build_display_markdown(const llm::Message &message) const
{
    QStringList parts;
    QVector<llm::Citation> citations;
    for (const auto &b : message.blocks) {
        if (b.type == QLatin1String("text")) {
            if (!b.text.isEmpty())
                parts << b.text;
            for (const auto &c : b.citations)
                citations.append(c);
        }
    }
    QString md = parts.join(QStringLiteral("\n\n"));

    // 把 [citation:N] 转成可点击链接：按 ``` 围栏分段，只处理围栏外的文本段，避免误改代码块内容
    if (!citations.isEmpty()) {
        const QStringList segments = md.split(QStringLiteral("```"), Qt::KeepEmptyParts);
        QString rebuilt;
        for (int i = 0; i < segments.size(); ++i) {
            if (i > 0)
                rebuilt += QStringLiteral("```");
            rebuilt += (i % 2 == 0) ? replace_citation_tokens(segments.at(i), citations)
                                    : segments.at(i);
        }
        md = rebuilt;

        QStringList links;
        for (int i = 0; i < citations.size(); ++i) {
            const auto &c = citations.at(i);
            if (!c.url.isEmpty())
                links << QStringLiteral("[%1](<%2>)").arg(i + 1).arg(clean_link_url(c.url));
        }
        if (!links.isEmpty())
            md += QStringLiteral("\n\n来源：") + links.join(QStringLiteral(" "));
    }
    return md;
}

/**
 * @brief       刷新工具步骤时间线
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      工具步骤数量
 * @doxygen_sig_fp 737fbd51ca6d9b07
 */
int MessageWidget::update_tools(const llm::Message &message)
{
    if (!m_tool_layout)
        return 0;
    while (QLayoutItem *item = m_tool_layout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    int count = 0;
    const bool streaming = (message.status == QLatin1String("streaming"));
    for (const auto &b : message.blocks) {
        if (b.type != QLatin1String("server_tool_use"))
            continue;
        QString kind = b.kind;
        if (kind.isEmpty()) {
            if (b.name == QLatin1String("deepseek_web_search"))
                kind = QStringLiteral("search");
            else if (b.name == QLatin1String("deepseek_read_url"))
                kind = QStringLiteral("read_link");
        }
        QString action;
        if (kind == QLatin1String("search")) {
            QString q = input_value(b.input, {QStringLiteral("query"), QStringLiteral("q"),
                                              QStringLiteral("queries")});
            action = QStringLiteral("搜索：") + q;
        } else if (kind == QLatin1String("open_page") || kind == QLatin1String("read_link")) {
            QString url = input_value(b.input, {QStringLiteral("url"), QStringLiteral("link"),
                                               QStringLiteral("urls")});
            action = QStringLiteral("读取：") + url;
        } else if (kind == QLatin1String("find_in_page")) {
            const QString q = input_value(b.input, {QStringLiteral("query"), QStringLiteral("pattern")});
            const QString url = input_value(b.input, {QStringLiteral("url")});
            action = QStringLiteral("页内查找：") + q + (url.isEmpty() ? QString() : QStringLiteral(" @ ") + url);
        } else {
            action = b.name + (b.input.isEmpty() ? QString() : QStringLiteral(" ") + compact_input(b.input));
        }

        // 查找对应结果块
        const llm::MessageBlock *result = nullptr;
        for (const auto &rb : message.blocks) {
            if (rb.type == QLatin1String("web_search_tool_result")
                || rb.type == QLatin1String("web_fetch_tool_result")) {
                if (!b.id.isEmpty() && rb.toolUseId == b.id) {
                    result = &rb;
                    break;
                }
            }
        }
        QString status_text;
        QString color = QStringLiteral("#57606a");
        if (result) {
            if (result->isError) {
                status_text = QStringLiteral("失败");
                color = QStringLiteral("#cf222e");
            } else {
                status_text = QStringLiteral("完成");
                color = QStringLiteral("#1a7f37");
            }
        } else if (streaming) {
            status_text = QStringLiteral("进行中");
            color = QStringLiteral("#9a6700");
        } else {
            status_text = QStringLiteral("未返回结果");
        }
        QLabel *label = new QLabel(QStringLiteral("• %1  [%2]").arg(action, status_text), m_tool_container);
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        label->setStyleSheet(QStringLiteral("color:%1;font-size:12px;").arg(color));
        m_tool_layout->addWidget(label);
        ++count;
    }
    m_tool_container->setVisible(count > 0);
    return count;
}

/**
 * @brief       刷新来源列表
 *
 * @param[in]   {sources} const QVector<llm::SourceItem>& 来源列表
 * @return      none
 * @doxygen_sig_fp d7374cadc045af97
 */
void MessageWidget::update_sources(const QVector<llm::SourceItem> &sources)
{
    if (!m_sources_view)
        return;
    if (sources.isEmpty()) {
        m_sources_toggle->setVisible(false);
        m_sources_view->setVisible(false);
        return;
    }
    m_sources_toggle->setText(QStringLiteral("来源（%1）").arg(sources.size()));
    m_sources_toggle->setArrowType(m_sources_expanded ? Qt::DownArrow : Qt::RightArrow);
    m_sources_toggle->setVisible(true);

    QString html = QStringLiteral("<html><body style='font-family:\"Microsoft YaHei UI\",sans-serif;font-size:12px;color:#57606a;'>");
    for (const auto &s : sources) {
        QString title = s.title.isEmpty() ? s.url : s.title;
        const QString url_enc = QUrl(s.url).toString(QUrl::FullyEncoded).toHtmlEscaped();
        QString meta_line;
        if (!s.siteName.isEmpty())
            meta_line += s.siteName.toHtmlEscaped();
        if (!s.pageAge.isEmpty()) {
            if (!meta_line.isEmpty())
                meta_line += QStringLiteral(" · ");
            meta_line += s.pageAge.toHtmlEscaped();
        }
        html += QStringLiteral("<div style='margin:6px 0;padding:6px 8px;background:#f6f8fa;border:1px solid #d0d7de;border-radius:6px;'>");
        html += QStringLiteral("<a href='%1' style='color:#0969da;text-decoration:none;font-weight:600;'>%2</a>")
                    .arg(url_enc, title.toHtmlEscaped());
        if (!meta_line.isEmpty())
            html += QStringLiteral("<br/><span style='color:#8c959f;font-size:11px;'>%1</span>").arg(meta_line);
        if (!s.snippet.isEmpty()) {
            QString snippet = s.snippet.simplified();
            if (snippet.size() > 160)
                snippet = snippet.left(157) + QStringLiteral("...");
            html += QStringLiteral("<br/><span style='color:#57606a;'>%1</span>").arg(snippet.toHtmlEscaped());
        }
        html += QStringLiteral("</div>");
    }
    html += QStringLiteral("</body></html>");
    m_sources_view->setHtml(html);
    m_sources_view->setVisible(m_sources_expanded);
}

/**
 * @brief       刷新错误提示与重试按钮
 *
 * @param[in]   {message} const llm::Message& 消息对象
 * @return      none
 * @doxygen_sig_fp 2d18a0c39a60d751
 */
void MessageWidget::update_error(const llm::Message &message)
{
    if (!m_error_bar)
        return;
    const bool is_error = (message.status == QLatin1String("error")
                           || message.status == QLatin1String("refusal"));
    if (!is_error) {
        m_error_bar->setVisible(false);
        return;
    }
    QString text = message.errorMessage;
    if (text.isEmpty())
        text = (message.status == QLatin1String("refusal")) ? QStringLiteral("模型拒绝回答该请求。")
                                                           : QStringLiteral("请求失败。");
    m_error_label->setText(text);
    m_retry_button->setVisible(message.errorRetryable);
    m_error_bar->setVisible(true);
}

/**
 * @brief       响应深度思考开关切换
 *
 * @param[in]   {checked} bool 是否勾选
 * @return      none
 * @doxygen_sig_fp 3cb5158195e747a2
 */
void MessageWidget::on_thinking_toggled(bool checked)
{
    m_thinking_expanded = checked;
    if (m_thinking_toggle)
        m_thinking_toggle->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    if (m_process_body)
        m_process_body->setVisible(checked && m_has_process);
}

/**
 * @brief       响应来源折叠开关切换
 *
 * @param[in]   {checked} bool 是否展开
 * @return      none
 * @doxygen_sig_fp 1bc0c9271b45c07f
 */
void MessageWidget::on_sources_toggled(bool checked)
{
    m_sources_expanded = checked;
    if (m_sources_toggle)
        m_sources_toggle->setArrowType(checked ? Qt::DownArrow : Qt::RightArrow);
    if (m_sources_view)
        m_sources_view->setVisible(checked);
    QTimer::singleShot(0, this, [this]() { adjust_heights(); });
}

/**
 * @brief       处理正文锚点点击
 *
 * @param[in]   {url} const QUrl& 请求地址
 * @return      none
 * @doxygen_sig_fp c70e720e64eb59d3
 */
void MessageWidget::on_content_anchor_clicked(const QUrl &url)
{
    const QUrl u = url;
    if (u.scheme() == QLatin1String("http") || u.scheme() == QLatin1String("https")) {
        QDesktopServices::openUrl(u);
        emit sources_requested(m_index, collect_sources(m_message));
    }
}

/**
 * @brief       处理来源区域链接点击
 *
 * @param[in]   {url} const QUrl& 请求地址
 * @return      none
 * @doxygen_sig_fp 5566be6f729ca9ba
 */
void MessageWidget::on_sources_anchor_clicked(const QUrl &url)
{
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
        QDesktopServices::openUrl(url);
        emit sources_requested(m_index, collect_sources(m_message));
    }
}

/**
 * @brief       按内容调整消息控件高度
 *
 * @return      none
 * @doxygen_sig_fp 58415aa11fffe641
 */
void MessageWidget::adjust_heights()
{
    if (m_content) {
        const int w = m_content->viewport()->width();
        if (w > 20) {
            m_content->document()->setTextWidth(w);
            const int h = static_cast<int>(m_content->document()->size().height()) + 8;
            m_content->setFixedHeight(qBound(24, h, 30000));
        }
    }
    if (m_sources_view && m_sources_view->isVisible()) {
        const int w = m_sources_view->viewport()->width();
        if (w > 20) {
            m_sources_view->document()->setTextWidth(w);
            const int h = static_cast<int>(m_sources_view->document()->size().height()) + 8;
            m_sources_view->setFixedHeight(qBound(24, h, 2000));
        }
    }
}

/**
 * @brief       处理控件尺寸变化事件
 *
 * @param[in]   {event} QResizeEvent* 事件对象
 * @return      none
 * @doxygen_sig_fp abd22811e3651bcf
 */
void MessageWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    QTimer::singleShot(0, this, [this]() { adjust_heights(); });
}