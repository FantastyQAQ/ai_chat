/**
 * @file        data_settings_page.cpp
 * @brief       设置「数据管理」页实现：历史对话 ZIP 导入导出与数据目录入口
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
#include "data_settings_page.h"

#include "history_archive.h"
#include "session_store.h"

#include <QDate>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

namespace {

/**
 * @brief       创建一行「说明 + 操作按钮」，行间用分割线隔开
 *
 * @param[in]   {title} const QString& 标题
 * @param[in]   {description} const QString& 说明文字
 * @param[out]  {button} QPushButton** 按钮输出
 * @param[in]   {parent} QWidget* 父对象
 * @return      行控件
 * @doxygen_sig_fp 82d347646534f467
 */
QWidget *make_row(const QString &title, const QString &description, QPushButton **button, QWidget *parent)
{
    QWidget *row = new QWidget(parent);
    QHBoxLayout *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 12, 0, 12);
    layout->setSpacing(16);

    QVBoxLayout *text = new QVBoxLayout();
    text->setSpacing(6);
    QLabel *title_label = new QLabel(title, row);
    title_label->setStyleSheet(QStringLiteral("font-size:15px;font-weight:600;color:#1f2328;"));
    QLabel *desc_label = new QLabel(description, row);
    desc_label->setWordWrap(true);
    desc_label->setStyleSheet(QStringLiteral("font-size:13px;color:#6e7781;"));
    text->addWidget(title_label);
    text->addWidget(desc_label);
    layout->addLayout(text, 1);

    *button = new QPushButton(row);
    (*button)->setCursor(Qt::PointingHandCursor);
    (*button)->setMinimumWidth(96);
    layout->addWidget(*button, 0, Qt::AlignVCenter);
    return row;
}

/**
 * @brief       创建水平分割线
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      分割线控件
 * @doxygen_sig_fp 65ada315212a5795
 */
QFrame *make_divider(QWidget *parent)
{
    QFrame *line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("color:#d0d7de;"));
    return line;
}

} // namespace

/**
 * @brief       构建数据管理页
 *
 * @param[in]   {settings} AppSettings* 设置对象
 * @param[in]   {store} SessionStore* 会话存储
 * @param[in]   {parent} QWidget* 父对象
 * @doxygen_sig_fp 1e1ae877d06865db
 */
DataSettingsPage::DataSettingsPage(AppSettings *settings, SessionStore *store, QWidget *parent)
    : QWidget(parent)
    , m_settings(settings)
    , m_store(store)
{
    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(0);

    QWidget *import_row = make_row(QStringLiteral("导入历史对话"),
                                   QStringLiteral("导入历史对话会覆盖全部本地对话和附件，支持 DeepSeek 导出的 ZIP 文件。"),
                                   &m_import_button, this);
    m_import_button->setText(QStringLiteral("导入"));
    connect(m_import_button, &QPushButton::clicked, this, &DataSettingsPage::on_import_clicked);
    root->addWidget(import_row);
    root->addWidget(make_divider(this));

    QWidget *export_row = make_row(QStringLiteral("导出所有历史对话"),
                                   QStringLiteral("包含所有历史对话及本地图片原件；其他附件仅保留文件信息，不包含 API Key。"),
                                   &m_export_button, this);
    m_export_button->setText(QStringLiteral("下载"));
    connect(m_export_button, &QPushButton::clicked, this, &DataSettingsPage::on_export_clicked);
    root->addWidget(export_row);
    root->addWidget(make_divider(this));

    QWidget *dir_row = new QWidget(this);
    QHBoxLayout *dir_layout = new QHBoxLayout(dir_row);
    dir_layout->setContentsMargins(0, 12, 0, 12);
    dir_layout->setSpacing(16);

    QVBoxLayout *dir_text = new QVBoxLayout();
    dir_text->setSpacing(6);
    QLabel *dir_title = new QLabel(QStringLiteral("数据目录"), dir_row);
    dir_title->setStyleSheet(QStringLiteral("font-size:15px;font-weight:600;color:#1f2328;"));
    m_dir_label = new QLabel(dir_row);
    m_dir_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_dir_label->setWordWrap(true);
    m_dir_label->setStyleSheet(QStringLiteral("font-size:13px;color:#6e7781;"));
    dir_text->addWidget(dir_title);
    dir_text->addWidget(m_dir_label);
    dir_layout->addLayout(dir_text, 1);

    QHBoxLayout *dir_buttons = new QHBoxLayout();
    dir_buttons->setSpacing(8);
    m_open_dir_button = new QPushButton(QStringLiteral("打开"), dir_row);
    m_open_dir_button->setCursor(Qt::PointingHandCursor);
    connect(m_open_dir_button, &QPushButton::clicked, this, &DataSettingsPage::on_open_data_dir);
    dir_buttons->addWidget(m_open_dir_button);
    m_change_dir_button = new QPushButton(QStringLiteral("更改目录"), dir_row);
    m_change_dir_button->setCursor(Qt::PointingHandCursor);
    connect(m_change_dir_button, &QPushButton::clicked, this, &DataSettingsPage::on_change_data_dir_clicked);
    dir_buttons->addWidget(m_change_dir_button);
    m_restore_dir_button = new QPushButton(QStringLiteral("恢复默认"), dir_row);
    m_restore_dir_button->setCursor(Qt::PointingHandCursor);
    connect(m_restore_dir_button, &QPushButton::clicked, this, &DataSettingsPage::on_restore_default_dir_clicked);
    dir_buttons->addWidget(m_restore_dir_button);
    dir_layout->addLayout(dir_buttons);

    root->addWidget(dir_row);
    root->addStretch(1);

    refresh_dir_controls();
    set_state(false, false);
}

/**
 * @brief       刷新数据目录显示与按钮状态
 *
 * @return      none
 * @doxygen_sig_fp 184251b7a5f85a67
 */
void DataSettingsPage::refresh_dir_controls()
{
    const bool configured = m_settings->has_custom_data_dir();
    const QString path = m_settings->data_dir();
    const bool customActive = configured && path != AppSettings::default_data_dir();
    if (m_dir_label) {
        const QString mode = !configured ? QStringLiteral("默认")
                                         : customActive ? QStringLiteral("自定义")
                                                        : QStringLiteral("自定义（当前不可用，已回退默认）");
        m_dir_label->setText(QStringLiteral("%1（%2）\n更改目录会把现有会话与附件迁移到新位置，迁移完成后自动重启应用生效。")
                                 .arg(QDir::toNativeSeparators(path), mode));
    }
    const QString blocked = m_streaming ? QStringLiteral("请先停止当前生成")
                                        : m_hasDrafts ? QStringLiteral("请先发送或移除输入区的附件") : QString();
    if (m_change_dir_button) {
        m_change_dir_button->setEnabled(blocked.isEmpty());
        m_change_dir_button->setToolTip(blocked);
    }
    if (m_restore_dir_button) {
        m_restore_dir_button->setEnabled(configured && blocked.isEmpty());
        m_restore_dir_button->setToolTip(!configured ? QStringLiteral("当前已是默认数据目录") : blocked);
    }
}

/**
 * @brief       更新导入导出按钮的可用状态
 *
 * @param[in]   {streaming} bool 是否正在生成回复
 * @param[in]   {hasDrafts} bool 输入区是否有未发送的附件
 * @return      none
 * @doxygen_sig_fp 81a3d2d9759ce042
 */
void DataSettingsPage::set_state(bool streaming, bool hasDrafts)
{
    m_streaming = streaming;
    m_hasDrafts = hasDrafts;
    // 导入会替换附件目录，生成中或有未发送附件时不允许
    m_import_button->setEnabled(!streaming && !hasDrafts);
    m_import_button->setToolTip(streaming ? QStringLiteral("请先停止当前生成")
                                          : hasDrafts ? QStringLiteral("请先发送或移除输入区的附件") : QString());
    m_export_button->setEnabled(!streaming);
    m_export_button->setToolTip(streaming ? QStringLiteral("请先停止当前生成") : QString());
    refresh_dir_controls();
}

/**
 * @brief       选择 ZIP 文件、确认后导入并替换全部本地会话
 * @return      none
 * @doxygen_sig_fp 0a509b685240d7fd
 */
void DataSettingsPage::on_import_clicked()
{
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("选择历史对话 ZIP 文件"), QString(),
                                                      QStringLiteral("DeepSeek 历史对话 (*.zip)"));
    if (path.isEmpty())
        return;

    QMessageBox confirm(this);
    confirm.setIcon(QMessageBox::Warning);
    confirm.setWindowTitle(QStringLiteral("导入历史对话"));
    confirm.setText(QStringLiteral("确认导入历史对话？"));
    confirm.setInformativeText(QStringLiteral("上传的历史对话会覆盖当前所有对话记录，是否确认导入？"));
    QPushButton *ok = confirm.addButton(QStringLiteral("确认导入"), QMessageBox::AcceptRole);
    confirm.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    confirm.exec();
    if (confirm.clickedButton() != ok)
        return;

    int count = 0;
    QString error;
    if (!HistoryArchive::import_from_file(*m_store, attachments_dir(), path, &count, &error)) {
        QMessageBox::warning(this, QStringLiteral("导入历史对话"),
                             QStringLiteral("文件导入失败，可能是文件格式错误或使用了旧版的对话导出 ZIP 文件，请前往 DeepSeek 重新导出历史对话文件后再次导入。\n\n%1")
                                 .arg(error));
        return;
    }
    QMessageBox::information(this, QStringLiteral("导入历史对话"),
                             QStringLiteral("已导入 %1 个对话").arg(count));
    emit history_imported();
}

/**
 * @brief       选择保存位置并导出全部历史对话
 * @return      none
 * @doxygen_sig_fp 5d4f90e31d96cdcb
 */
void DataSettingsPage::on_export_clicked()
{
    const QString name = QStringLiteral("deepseek_data-%1.zip").arg(QDate::currentDate().toString(QStringLiteral("yyyy-MM-dd")));
    const QString start = QDir(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).filePath(name);
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出所有历史对话"), start,
                                                      QStringLiteral("ZIP 文件 (*.zip)"));
    if (path.isEmpty())
        return;

    QString error;
    if (!HistoryArchive::export_to_file(*m_store, path, &error)) {
        QMessageBox::warning(this, QStringLiteral("导出历史对话"), error);
        return;
    }
    QMessageBox::information(this, QStringLiteral("导出历史对话"),
                             QStringLiteral("已导出到：%1").arg(path));
}

/**
 * @brief       打开应用数据目录
 * @return      none
 * @doxygen_sig_fp b95e80b7b3d4e437
 */
void DataSettingsPage::on_open_data_dir()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_settings->data_dir()));
}

/**
 * @brief       选择新目录并迁移数据
 *
 * @return      none
 * @doxygen_sig_fp a7e7e4f8edf1ace4
 */
void DataSettingsPage::on_change_data_dir_clicked()
{
    if (m_streaming || m_hasDrafts)
        return;
    const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择新的数据目录"), QDir::homePath(),
                                                          QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
    if (dir.isEmpty())
        return;
    migrate_to_dir(dir, false);
}

/**
 * @brief       迁移回默认数据目录
 *
 * @return      none
 * @doxygen_sig_fp f3e728490ed4dc8d
 */
void DataSettingsPage::on_restore_default_dir_clicked()
{
    if (m_streaming || m_hasDrafts)
        return;
    const QString default_dir = AppSettings::default_data_dir();
    if (m_settings->data_dir() == default_dir) {
        // 自定义目录不可用时已回退默认，只需清除失效配置
        m_settings->set_data_dir(QString());
        m_settings->sync();
        refresh_dir_controls();
        return;
    }
    migrate_to_dir(default_dir, true);
}

/**
 * @brief       确认后将数据迁移到目标目录并发出重启请求
 *
 * @param[in]   {target} const QString& 目标数据目录
 * @param[in]   {restore_default} bool 是否为恢复默认目录
 * @return      none
 * @doxygen_sig_fp d848a4b8da00ad60
 */
void DataSettingsPage::migrate_to_dir(const QString &target, bool restore_default)
{
    const QString current = m_settings->data_dir();
    const QString trimmed = target.trimmed();
    if (trimmed.isEmpty())
        return;
    const QString target_path = QDir::cleanPath(QDir::fromNativeSeparators(trimmed));

    QMessageBox confirm(this);
    confirm.setIcon(QMessageBox::Question);
    confirm.setWindowTitle(QStringLiteral("更改数据目录"));
    confirm.setText(restore_default ? QStringLiteral("确认恢复默认数据目录？") : QStringLiteral("确认更改数据目录？"));
    confirm.setInformativeText(QStringLiteral("当前目录：%1\n新目录：%2\n\n迁移会把当前会话和附件复制到新目录，并在完成后自动重启应用。")
                                   .arg(QDir::toNativeSeparators(current), QDir::toNativeSeparators(target_path)));
    QPushButton *ok = confirm.addButton(QStringLiteral("迁移并重启"), QMessageBox::AcceptRole);
    confirm.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    confirm.exec();
    if (confirm.clickedButton() != ok)
        return;

    QString error;
    if (!AppSettings::migrate_data_dir(current, target_path, &error)) {
        QMessageBox::warning(this, QStringLiteral("更改数据目录"), error);
        return;
    }
    if (restore_default)
        m_settings->set_data_dir(QString());
    else
        m_settings->set_data_dir(target_path);
    m_settings->sync();
    refresh_dir_controls();

    QMessageBox::information(this, QStringLiteral("更改数据目录"),
                             QStringLiteral("数据已迁移到：\n%1\n\n应用将自动重启以使用新目录。")
                                 .arg(QDir::toNativeSeparators(restore_default ? AppSettings::default_data_dir()
                                                                               : target_path)));
    emit restart_requested();
}

/**
 * @brief       返回附件目录路径，与 AttachmentManager 的目录保持一致
 *
 * @return      字符串结果
 * @doxygen_sig_fp 25cf4f5f20a8137d
 */
QString DataSettingsPage::attachments_dir() const
{
    return QDir(m_settings->data_dir()).filePath(QStringLiteral("attachments"));
}
