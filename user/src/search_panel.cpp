/**
 * @file        search_panel.cpp
 * @brief       来源抽屉控件实现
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
#include "search_panel.h"

#include "theme.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QUrl>
#include <QVBoxLayout>

/**
 * @brief       构造来源抽屉控件
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 216d75b8fe97a21b
 */
SearchPanel::SearchPanel(QWidget *parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("searchPanel"));
    setMinimumWidth(280);
    setMaximumWidth(380);
    setStyleSheet(QStringLiteral("QFrame#searchPanel{background:#f6f8fa;border-left:1px solid #d0d7de;}"));

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(12, 10, 12, 12);
    root->setSpacing(8);

    QHBoxLayout *header = new QHBoxLayout();
    header->setContentsMargins(0, 0, 0, 0);
    m_title = new QLabel(QStringLiteral("来源"), this);
    m_title->setStyleSheet(QStringLiteral("color:#1f2328;font-size:14px;font-weight:600;"));
    header->addWidget(m_title);
    header->addStretch(1);
    m_close = new QToolButton(this);
    m_close->setText(QStringLiteral("×"));
    m_close->setToolTip(QStringLiteral("关闭来源面板"));
    m_close->setCursor(Qt::PointingHandCursor);
    m_close->setStyleSheet(QStringLiteral(
        "QToolButton{border:none;border-radius:4px;color:#57606a;font-size:16px;padding:0 5px;}"
        "QToolButton:hover{background:#eaeef2;color:#1f2328;}"));
    connect(m_close, &QToolButton::clicked, this, &SearchPanel::close_requested);
    header->addWidget(m_close);
    root->addLayout(header);

    m_view = new QTextBrowser(this);
    m_view->setObjectName(QStringLiteral("searchPanelView"));
    m_view->setFrameShape(QFrame::NoFrame);
    m_view->setReadOnly(true);
    m_view->setOpenLinks(false);
    m_view->setOpenExternalLinks(false);
    m_view->setStyleSheet(QStringLiteral("QTextBrowser{background:transparent;border:none;}"));
    m_view->document()->setDocumentMargin(2);
    connect(m_view, &QTextBrowser::anchorClicked, this, &SearchPanel::on_anchor_clicked);
    root->addWidget(m_view, 1);
    connect(Theme::notifier(), &ThemeNotifier::changed, this, [this]() {
        const QVector<llm::SourceItem> copy = m_sources;
        if (!copy.isEmpty())
            set_sources(copy);
    });
}

/**
 * @brief       设置来源
 *
 * @param[in]   {sources} const QVector<llm::SourceItem>& 来源列表
 * @return      none
 * @doxygen_sig_fp 710e3aba090e39fe
 */
void SearchPanel::set_sources(const QVector<llm::SourceItem> &sources)
{
    m_sources = sources;
    m_title->setText(QStringLiteral("来源（%1）").arg(sources.size()));
    if (sources.isEmpty()) {
        m_view->setHtml(Theme::adapt(
            QStringLiteral("<p style='color:#8c959f;font-size:12px;'>当前回答没有可展示的来源。</p>")));
        return;
    }
    QString html = QStringLiteral(
        "<html><body style='font-family:\"Microsoft YaHei UI\",sans-serif;font-size:12px;color:#57606a;'>");
    int idx = 0;
    for (const auto &s : sources) {
        ++idx;
        const QString title = s.title.isEmpty() ? s.url : s.title;
        const QString url_enc = QUrl(s.url).toString(QUrl::FullyEncoded).toHtmlEscaped();
        QString meta_line;
        if (!s.siteName.isEmpty())
            meta_line += s.siteName.toHtmlEscaped();
        if (!s.pageAge.isEmpty()) {
            if (!meta_line.isEmpty())
                meta_line += QStringLiteral(" · ");
            meta_line += s.pageAge.toHtmlEscaped();
        }
        html += QStringLiteral(
            "<div style='margin:0 0 10px 0;padding:8px 10px;background:#ffffff;border:1px solid #d0d7de;border-radius:6px;'>");
        html += QStringLiteral("<div style='color:#8c959f;font-size:11px;margin-bottom:2px;'>%1</div>").arg(idx);
        html += QStringLiteral("<a href='%1' style='color:#0969da;text-decoration:none;font-weight:600;font-size:13px;'>%2</a>")
                    .arg(url_enc, title.toHtmlEscaped());
        if (!meta_line.isEmpty())
            html += QStringLiteral("<br/><span style='color:#8c959f;font-size:11px;'>%1</span>").arg(meta_line);
        if (!s.snippet.isEmpty()) {
            QString snippet = s.snippet.simplified();
            if (snippet.size() > 220)
                snippet = snippet.left(217) + QStringLiteral("...");
            html += QStringLiteral("<br/><span style='color:#57606a;'>%1</span>").arg(snippet.toHtmlEscaped());
        }
        html += QStringLiteral("</div>");
    }
    html += QStringLiteral("</body></html>");
    m_view->setHtml(Theme::adapt(html));
}

/**
 * @brief       清空来源展示
 *
 * @return      none
 * @doxygen_sig_fp 9b546cbb7fc8fc35
 */
void SearchPanel::clear_sources()
{
    m_sources.clear();
    m_title->setText(QStringLiteral("来源"));
    m_view->clear();
}

/**
 * @brief       处理正文链接点击
 *
 * @param[in]   {url} const QUrl& 请求地址
 * @return      none
 * @doxygen_sig_fp b19c119e10b81714
 */
void SearchPanel::on_anchor_clicked(const QUrl &url)
{
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))
        QDesktopServices::openUrl(url);
}