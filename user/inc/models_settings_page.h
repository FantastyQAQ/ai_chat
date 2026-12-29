/**
 * @file        models_settings_page.h
 * @brief       设置「模型」页接口声明：DeepSeek 账号、自定义提供商与第三方模型提供商的配置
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
#include "model_provider.h"

#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

/// 模型页：列出各提供商的配置卡片，并提供第三方提供商与自定义 API 两种编辑方式
class ModelsSettingsPage : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief       构建模型页并加载已保存的提供商
     *
     * @param[in]   {settings} AppSettings* 设置对象
     * @param[in]   {parent} QWidget* 父对象
     */
    explicit ModelsSettingsPage(AppSettings *settings, QWidget *parent = nullptr);

signals:
    /// 提供商列表保存后发出，主窗口据此刷新模型选择器
    void providers_changed();

private slots:
    /**
     * @brief       打开编辑器以添加新的提供商（默认第三方模式）
     * @return      none
     * @doxygen_sig_fp 949d1b257bf778f6
     */
    void on_add_provider();
    /**
     * @brief       打开编辑器以修改已有提供商
     *
     * @param[in]   {id} const QString& 提供商 ID
     * @return      none
     * @doxygen_sig_fp 1bc4821a1c7ae051
     */
    void on_edit_provider(const QString &id);
    /**
     * @brief       删除指定提供商（含 DeepSeek 账号与第三方提供商）
     *
     * @param[in]   {id} const QString& 提供商 ID
     * @return      none
     * @doxygen_sig_fp a3d38d531e6d4f3a
     */
    void on_delete_provider(const QString &id);
    /**
     * @brief       切换「第三方模型提供商」与「自定义模型 API」页签
     *
     * @param[in]   {custom} bool 是否为自定义模式
     * @return      none
     * @doxygen_sig_fp 6d0168db34b0b47b
     */
    void on_mode_changed(bool custom);
    /**
     * @brief       选中内置目录中的提供商时，填入其端点与协议
     *
     * @param[in]   {index} int 下拉框索引
     * @return      none
     * @doxygen_sig_fp 177cf2954f889c2e
     */
    void on_catalog_changed(int index);
    /**
     * @brief       展开或收起高级设置
     *
     * @param[in]   {checked} bool 是否展开
     * @return      none
     * @doxygen_sig_fp 913d47c70a78f703
     */
    void on_toggle_advanced(bool checked);
    /**
     * @brief       通过提供商的 models 接口获取可用模型并加入列表
     * @return      none
     * @doxygen_sig_fp 55952b488d2e5105
     */
    void on_fetch_models();
    /**
     * @brief       将输入框中的模型 ID 加入列表
     * @return      none
     * @doxygen_sig_fp cf62f5fa0b612f86
     */
    void on_add_model();
    /**
     * @brief       移除列表中选中的模型
     * @return      none
     * @doxygen_sig_fp b317259112bd5346
     */
    void on_remove_models();
    /**
     * @brief       校验编辑内容并保存
     * @return      none
     * @doxygen_sig_fp a6941547671c9e56
     */
    void on_save();
    /**
     * @brief       放弃编辑并收起编辑器
     * @return      none
     * @doxygen_sig_fp 3f160d83a893b8e1
     */
    void on_cancel();

private:
    /**
     * @brief       构建编辑器面板（页签、提供商/名称、密钥、模型列表与高级设置）
     *
     * @return      编辑器控件
     * @doxygen_sig_fp 4d3c296d6e417771
     */
    QFrame *build_editor();
    /**
     * @brief       根据当前模式与提供商显示或隐藏编辑器中的行
     * @return      none
     * @doxygen_sig_fp 90b97679b8a3c867
     */
    void refresh_mode_rows();
    /**
     * @brief       读取编辑器当前内容，不做校验
     *
     * @return      提供商配置
     * @doxygen_sig_fp 87d35c240a043f42
     */
    ModelProvider editor_provider() const;
    /**
     * @brief       重新生成全部提供商卡片
     * @return      none
     * @doxygen_sig_fp 2be14bd36e3bef48
     */
    void reload_cards();
    /**
     * @brief       构建一张提供商卡片
     *
     * @param[in]   {provider} const ModelProvider& 提供商配置
     * @return      卡片控件
     * @doxygen_sig_fp 5919b4cd33e7b49e
     */
    QWidget *make_card(const ModelProvider &provider);
    /**
     * @brief       打开编辑器并填入提供商配置
     *
     * @param[in]   {provider} const ModelProvider& 提供商配置，id 为空表示新建
     * @param[in]   {customMode} bool 新建时是否为自定义模式
     * @return      none
     * @doxygen_sig_fp 8c9782c2b0158f29
     */
    void open_editor(const ModelProvider &provider, bool customMode);
    /**
     * @brief       收起编辑器
     * @return      none
     * @doxygen_sig_fp 2fd8a54b93011bbc
     */
    void close_editor();
    /**
     * @brief       从编辑器读取并校验提供商配置
     *
     * @param[out]  {out} ModelProvider* 配置输出
     * @param[out]  {error} QString* 错误信息输出
     * @return      校验是否通过
     * @doxygen_sig_fp 6fa8a2ba8ed4bfd3
     */
    bool collect_editor(ModelProvider *out, QString *error) const;
    /**
     * @brief       向模型列表追加一项（已存在时忽略）
     *
     * @param[in]   {model} const QString& 模型 ID
     * @return      是否新增
     * @doxygen_sig_fp 48076b1a894df629
     */
    bool add_model_item(const QString &model);
    /**
     * @brief       显示编辑器底部的状态提示
     *
     * @param[in]   {text} const QString& 文本内容
     * @param[in]   {error} bool 是否为错误
     * @return      none
     * @doxygen_sig_fp 2982e8efd1660c2f
     */
    void set_status(const QString &text, bool error);

    AppSettings *m_settings = nullptr;
    QNetworkAccessManager *m_nam = nullptr;

    QVBoxLayout *m_cards_layout = nullptr;
    QPushButton *m_restore_deepseek_button = nullptr;
    QFrame *m_editor = nullptr;
    QLabel *m_editor_title = nullptr;
    QLabel *m_editor_desc = nullptr;
    QWidget *m_mode_row = nullptr;
    QWidget *m_catalog_row = nullptr;
    QWidget *m_name_row = nullptr;
    QPushButton *m_mode_third = nullptr;
    QPushButton *m_mode_custom = nullptr;
    QComboBox *m_catalog_combo = nullptr;
    QLineEdit *m_name_edit = nullptr;
    QLineEdit *m_key_edit = nullptr;
    QLabel *m_key_hint = nullptr;
    QListWidget *m_model_list = nullptr;
    QLineEdit *m_model_edit = nullptr;
    QPushButton *m_fetch_button = nullptr;
    QPushButton *m_remove_button = nullptr;
    QToolButton *m_advanced_toggle = nullptr;
    QWidget *m_advanced_body = nullptr;
    QLineEdit *m_base_url_edit = nullptr;
    QComboBox *m_protocol_combo = nullptr;
    QLabel *m_status_label = nullptr;
    QPushButton *m_save_button = nullptr;

    QString m_editing_id;      // 正在编辑的提供商 ID，空表示新建
    bool m_editing = false;
    bool m_custom_mode = false;
};
