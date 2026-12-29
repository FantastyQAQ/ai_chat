/**
 * @file        settings_dialog.h
 * @brief       设置对话框接口声明：通用设置、模型与数据管理三页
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

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QStackedWidget>

class DataSettingsPage;
class ModelsSettingsPage;
class SessionStore;

/// 设置对话框：左侧导航，右侧依次为通用设置、模型与数据管理
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief       构建设置对话框并加载当前配置
     *
     * @param[in]   {settings} AppSettings* 设置对象
     * @param[in]   {store} SessionStore* 会话存储，用于历史对话导入导出
     * @param[in]   {streaming} bool 是否正在生成回复
     * @param[in]   {hasDrafts} bool 输入区是否有未发送的附件
     * @param[in]   {parent} QWidget* 父对象
     */
    explicit SettingsDialog(AppSettings *settings, SessionStore *store, bool streaming, bool hasDrafts,
                            QWidget *parent = nullptr);

    /**
     * @brief       数据目录迁移后是否需要重启应用
     *
     * @return      判断结果
     * @doxygen_sig_fp 5d8096a0a4777956
     */
    bool restart_requested() const { return m_restart_requested; }

signals:
    /**
     * @brief       历史对话导入成功后发出
     *
     * @return      none
     * @doxygen_sig_fp 925f04af36b99501
     */
    void history_imported();
    /**
     * @brief       提供商列表保存后发出
     *
     * @return      none
     * @doxygen_sig_fp 65e645be9624ebf0
     */
    void providers_changed();

private slots:
    /**
     * @brief       校验并保存通用设置后关闭对话框
     * @return      none
     * @doxygen_sig_fp a6941547671c9e56
     */
    void on_save();
    /**
     * @brief       数据目录迁移完成后关闭对话框并标记需要重启
     * @return      none
     * @doxygen_sig_fp 881e4097edd74ce0
     */
    void on_restart_requested();

private:
    /**
     * @brief       构建通用设置页
     *
     * @return      页面控件
     * @doxygen_sig_fp 38b8d766096111df
     */
    QWidget *build_general_page();

    AppSettings *m_settings = nullptr;
    QListWidget *m_nav = nullptr;
    QStackedWidget *m_pages = nullptr;
    QCheckBox *m_thinking_check = nullptr;
    QCheckBox *m_search_check = nullptr;
    QLineEdit *m_max_tokens_edit = nullptr;
    QComboBox *m_theme_combo = nullptr;
    bool m_restart_requested = false;
};
