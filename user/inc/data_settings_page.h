/**
 * @file        data_settings_page.h
 * @brief       设置「数据管理」页接口声明：历史对话导入导出与应用数据目录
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

#include "app_settings.h"

#include <QPushButton>
#include <QWidget>

class QLabel;
class SessionStore;

/// 数据管理页：导入 DeepSeek 导出的历史对话 ZIP、导出全部历史对话、管理数据目录
class DataSettingsPage : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief       构建数据管理页
     *
     * @param[in]   {settings} AppSettings* 设置对象
     * @param[in]   {store} SessionStore* 会话存储
     * @param[in]   {parent} QWidget* 父对象
     */
    explicit DataSettingsPage(AppSettings *settings, SessionStore *store, QWidget *parent = nullptr);

    /**
     * @brief       更新导入导出按钮的可用状态
     *
     * @param[in]   {streaming} bool 是否正在生成回复
     * @param[in]   {hasDrafts} bool 输入区是否有未发送的附件
     * @return      none
     * @doxygen_sig_fp 0a5ed6855d138ba2
     */
    void set_state(bool streaming, bool hasDrafts);

signals:
    /**
     * @brief       导入成功后发出，主窗口据此重载会话列表
     *
     * @return      none
     * @doxygen_sig_fp 925f04af36b99501
     */
    void history_imported();
    /**
     * @brief       数据目录变更并完成迁移后发出，主窗口据此重启应用
     *
     * @return      none
     * @doxygen_sig_fp b296afb9fefee6d5
     */
    void restart_requested();

private slots:
    /**
     * @brief       选择 ZIP 文件、确认后导入并替换全部本地会话
     * @return      none
     * @doxygen_sig_fp 0df779ff9a320734
     */
    void on_import_clicked();
    /**
     * @brief       选择保存位置并导出全部历史对话
     * @return      none
     * @doxygen_sig_fp cbb03ee9ec87220a
     */
    void on_export_clicked();
    /**
     * @brief       打开应用数据目录
     * @return      none
     * @doxygen_sig_fp 59025233e0f234da
     */
    void on_open_data_dir();
    /**
     * @brief       选择新目录并迁移数据
     * @return      none
     * @doxygen_sig_fp 99d60189ff51fbf4
     */
    void on_change_data_dir_clicked();
    /**
     * @brief       迁移回默认数据目录
     * @return      none
     * @doxygen_sig_fp 2e3b14f7bf1b6a48
     */
    void on_restore_default_dir_clicked();

private:
    /**
     * @brief       返回附件目录路径
     *
     * @return      字符串结果
     * @doxygen_sig_fp ae65748115380b11
     */
    QString attachments_dir() const;
    /**
     * @brief       刷新数据目录显示与按钮状态
     *
     * @return      none
     * @doxygen_sig_fp 1d0329ad5efbdea5
     */
    void refresh_dir_controls();
    /**
     * @brief       将数据迁移到目标目录并发出重启请求
     *
     * @param[in]   {target} const QString& 目标数据目录
     * @param[in]   {restore_default} bool 是否为恢复默认目录
     * @return      none
     * @doxygen_sig_fp 196e45c729da078d
     */
    void migrate_to_dir(const QString &target, bool restore_default);

    AppSettings *m_settings = nullptr;
    SessionStore *m_store = nullptr;
    QPushButton *m_import_button = nullptr;
    QPushButton *m_export_button = nullptr;
    QLabel *m_dir_label = nullptr;
    QPushButton *m_open_dir_button = nullptr;
    QPushButton *m_change_dir_button = nullptr;
    QPushButton *m_restore_dir_button = nullptr;
    bool m_streaming = false;
    bool m_hasDrafts = false;
};
