/**
 * @file        settings_dialog.cpp
 * @brief       设置对话框实现：通用设置、模型与数据管理三页的组装与保存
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
#include "settings_dialog.h"

#include "data_settings_page.h"
#include "models_settings_page.h"

#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

/**
 * @brief       构建设置对话框并加载当前配置
 *
 * @param[in]   {settings} AppSettings* 设置对象
 * @param[in]   {store} SessionStore* 会话存储，用于历史对话导入导出
 * @param[in]   {streaming} bool 是否正在生成回复
 * @param[in]   {hasDrafts} bool 输入区是否有未发送的附件
 * @param[in]   {parent} QWidget* 父对象
 * @doxygen_sig_fp 47309c1a2a209669
 */
SettingsDialog::SettingsDialog(AppSettings *settings, SessionStore *store, bool streaming, bool hasDrafts,
                               QWidget *parent)
    : QDialog(parent)
    , m_settings(settings)
{
    setWindowTitle(QStringLiteral("设置"));
    setModal(true);
    resize(860, 600);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    QHBoxLayout *body = new QHBoxLayout();
    body->setSpacing(12);
    m_nav = new QListWidget(this);
    m_nav->setFixedWidth(170);
    m_nav->setStyleSheet(QStringLiteral("QListWidget{border:none;background:#f6f8fa;border-radius:8px;padding:6px;}"
                                        "QListWidget::item{height:36px;padding-left:10px;border-radius:6px;}"
                                        "QListWidget::item:selected{background:#eaeef2;color:#1f2328;}"));
    m_pages = new QStackedWidget(this);

    m_pages->addWidget(build_general_page());

    ModelsSettingsPage *models = new ModelsSettingsPage(m_settings, this);
    QScrollArea *models_scroll = new QScrollArea(this);
    models_scroll->setWidgetResizable(true);
    models_scroll->setFrameShape(QFrame::NoFrame);
    models_scroll->setWidget(models);
    m_pages->addWidget(models_scroll);
    connect(models, &ModelsSettingsPage::providers_changed, this, &SettingsDialog::providers_changed);

    DataSettingsPage *data = new DataSettingsPage(m_settings, store, this);
    data->set_state(streaming, hasDrafts);
    m_pages->addWidget(data);
    connect(data, &DataSettingsPage::history_imported, this, &SettingsDialog::history_imported);
    connect(data, &DataSettingsPage::restart_requested, this, &SettingsDialog::on_restart_requested);

    m_nav->addItem(QStringLiteral("通用设置"));
    m_nav->addItem(QStringLiteral("模型"));
    m_nav->addItem(QStringLiteral("数据管理"));
    connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);

    body->addWidget(m_nav);
    body->addWidget(m_pages, 1);
    root->addLayout(body, 1);

    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->addStretch(1);
    QPushButton *cancel = new QPushButton(QStringLiteral("取消"), this);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    QPushButton *save = new QPushButton(QStringLiteral("保存"), this);
    save->setDefault(true);
    connect(save, &QPushButton::clicked, this, &SettingsDialog::on_save);
    buttons->addWidget(cancel);
    buttons->addWidget(save);
    root->addLayout(buttons);
}

/**
 * @brief       构建通用设置页
 *
 * @return      页面控件
 * @doxygen_sig_fp cf20a1a1fedc7b22
 */
QWidget *SettingsDialog::build_general_page()
{
    QWidget *page = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(14);

    QLabel *title = new QLabel(QStringLiteral("通用设置"), page);
    title->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;color:#1f2328;"));
    layout->addWidget(title);

    QHBoxLayout *theme_row = new QHBoxLayout();
    QLabel *theme_label = new QLabel(QStringLiteral("主题"), page);
    m_theme_combo = new QComboBox(page);
    m_theme_combo->addItem(QStringLiteral("浅色"), false);
    m_theme_combo->addItem(QStringLiteral("深色"), true);
    m_theme_combo->setToolTip(QStringLiteral("切换主题后立即生效，无需重启应用"));
    m_theme_combo->setMaximumWidth(180);
    m_theme_combo->setCurrentIndex(m_settings->dark_theme() ? 1 : 0);
    theme_row->addWidget(theme_label);
    theme_row->addWidget(m_theme_combo, 1);
    theme_row->addStretch(1);
    layout->addLayout(theme_row);

    m_thinking_check = new QCheckBox(QStringLiteral("默认开启深度思考（仅 DeepSeek 账号）"), page);
    m_search_check = new QCheckBox(QStringLiteral("默认开启联网搜索（仅 DeepSeek 账号）"), page);
    layout->addWidget(m_thinking_check);
    layout->addWidget(m_search_check);

    QHBoxLayout *max_row = new QHBoxLayout();
    QLabel *max_label = new QLabel(QStringLiteral("最大输出 Token（max_tokens）"), page);
    m_max_tokens_edit = new QLineEdit(page);
    m_max_tokens_edit->setPlaceholderText(QStringLiteral("留空表示不发送；Messages 协议未填写时使用 8192"));
    max_row->addWidget(max_label);
    max_row->addWidget(m_max_tokens_edit, 1);
    layout->addLayout(max_row);

    QHBoxLayout *dir_row = new QHBoxLayout();
    QLabel *dir_label = new QLabel(QStringLiteral("应用数据目录：%1").arg(m_settings->data_dir()), page);
    dir_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    dir_label->setWordWrap(true);
    dir_label->setStyleSheet(QStringLiteral("font-size:12px;color:#57606a;"));
    QPushButton *open_dir = new QPushButton(QStringLiteral("打开"), page);
    connect(open_dir, &QPushButton::clicked, this,
            [this]() { QDesktopServices::openUrl(QUrl::fromLocalFile(m_settings->data_dir())); });
    dir_row->addWidget(dir_label, 1);
    dir_row->addWidget(open_dir);
    layout->addLayout(dir_row);
    layout->addStretch(1);

    m_thinking_check->setChecked(m_settings->thinking_default());
    m_search_check->setChecked(m_settings->search_default());
    const int mt = m_settings->max_tokens();
    m_max_tokens_edit->setText(mt > 0 ? QString::number(mt) : QString());
    return page;
}

/**
 * @brief       校验并保存通用设置后关闭对话框
 * @return      none
 * @doxygen_sig_fp 320834b2ab9466f0
 */
void SettingsDialog::on_save()
{
    int max_tokens = 0;
    const QString mt_text = m_max_tokens_edit->text().trimmed();
    if (!mt_text.isEmpty()) {
        bool ok = false;
        max_tokens = mt_text.toInt(&ok);
        if (!ok || max_tokens <= 0) {
            QMessageBox::warning(this, QStringLiteral("设置"), QStringLiteral("max_tokens 必须是正整数，或留空。"));
            return;
        }
    }
    m_settings->set_thinking_default(m_thinking_check->isChecked());
    m_settings->set_search_default(m_search_check->isChecked());
    m_settings->set_max_tokens(max_tokens);
    m_settings->set_dark_theme(m_theme_combo->currentData().toBool());
    m_settings->sync();
    accept();
}

/**
 * @brief       数据目录迁移完成后关闭对话框并标记需要重启
 * @return      none
 * @doxygen_sig_fp 682c1210a19b6377
 */
void SettingsDialog::on_restart_requested()
{
    m_restart_requested = true;
    accept();
}
