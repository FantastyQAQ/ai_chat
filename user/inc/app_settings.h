/**
 * @file        app_settings.h
 * @brief       应用设置封装接口声明（QSettings INI 读写与变更通知）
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

#include "model_provider.h"

#include <QByteArray>
#include <QObject>
#include <QSettings>
#include <QString>
#include <QVector>

/// 应用设置封装（QSettings INI，组织名 lch，应用名 ai_chat）
class AppSettings : public QObject {
    Q_OBJECT
public:
    /**
     * @brief       构造应用设置对象并绑定 INI 配置
     *
     */
    explicit AppSettings(QObject *parent = nullptr);

    /**
     * @brief       读取已保存的 API Key
     *
     * @return      字符串结果
     * @doxygen_sig_fp f51411fdf877ab62
     */
    QString api_key() const;
    /**
     * @brief       保存 API Key 并发出变更信号
     *
     * @param[in]   {key} const QString& API Key
     * @return      none
     * @doxygen_sig_fp 3e073e56eea9dbb9
     */
    void set_api_key(const QString &key);

    /**
     * @brief       读取 API 根地址（未设置时用默认值）
     *
     * @return      字符串结果
     * @doxygen_sig_fp a8b398611e93a97c
     */
    QString base_url() const;
    /**
     * @brief       保存 API 根地址并发出变更信号
     *
     * @param[in]   {url} const QString& 请求地址
     * @return      none
     * @doxygen_sig_fp e981fddfa12f9ac0
     */
    void set_base_url(const QString &url);

    /**
     * @brief       读取全部模型提供商（未保存过列表时补入默认 DeepSeek 账号并迁移旧版单个 Key）
     *
     * @return      提供商列表
     * @doxygen_sig_fp e195d487fc7c7fa6
     */
    QVector<ModelProvider> providers() const;
    /**
     * @brief       保存全部模型提供商（清理旧版单 Key 字段）并发出变更信号
     *
     * @param[in]   {list} const QVector<ModelProvider>& 提供商列表
     * @return      none
     * @doxygen_sig_fp 43fefbbbc1de0577
     */
    void set_providers(const QVector<ModelProvider> &list);
    /**
     * @brief       按 ID 读取提供商，不存在时返回空配置
     *
     * @param[in]   {id} const QString& 提供商 ID
     * @return      提供商配置
     * @doxygen_sig_fp 0af2bd98f35a6bc9
     */
    ModelProvider provider(const QString &id) const;
    /**
     * @brief       读取当前选中的提供商 ID
     *
     * @return      字符串结果
     * @doxygen_sig_fp fa44d16e3f4f0805
     */
    QString selected_provider_id() const;
    /**
     * @brief       读取当前选中的模型 ID（未设置时取所选提供商的第一个模型）
     *
     * @return      字符串结果
     * @doxygen_sig_fp 9d2c604720ccbaf0
     */
    QString selected_model() const;
    /**
     * @brief       保存当前选中的提供商与模型并发出变更信号
     *
     * @param[in]   {providerId} const QString& 提供商 ID
     * @param[in]   {model} const QString& 模型 ID
     * @return      none
     * @doxygen_sig_fp e61629b98488f255
     */
    void set_selected_model(const QString &providerId, const QString &model);

    /**
     * @brief       读取默认是否开启深度思考
     *
     * @return      判断结果
     * @doxygen_sig_fp b6088757ce03feed
     */
    bool thinking_default() const;
    /**
     * @brief       保存深度思考默认开关
     *
     * @param[in]   {enabled} bool 是否启用
     * @return      none
     * @doxygen_sig_fp 348e8bc9275756bc
     */
    void set_thinking_default(bool enabled);

    /**
     * @brief       读取默认是否开启联网搜索
     *
     * @return      判断结果
     * @doxygen_sig_fp e81672c104e43d1a
     */
    bool search_default() const;
    /**
     * @brief       保存联网搜索默认开关
     *
     * @param[in]   {enabled} bool 是否启用
     * @return      none
     * @doxygen_sig_fp cde0f7a7e00006b9
     */
    void set_search_default(bool enabled);

    /**
     * @brief       读取最大输出 Token 数（0 表示未设置）
     *
     * @return      整数结果
     * @doxygen_sig_fp a9625ed47c931fbc
     */
    int max_tokens() const;
    /**
     * @brief       保存最大输出 Token 数
     *
     * @param[in]   {value} int 设置值
     * @return      none
     * @doxygen_sig_fp 37ae0ea8645b61c9
     */
    void set_max_tokens(int value);

    /**
     * @brief       读取是否使用深色主题
     *
     * @return      深色返回 true
     * @doxygen_sig_fp 9ac82e809733723b
     */
    bool dark_theme() const;
    /**
     * @brief       保存是否使用深色主题并发出变更信号
     *
     * @param[in]   {dark} bool 是否深色
     * @return      none
     * @doxygen_sig_fp 3d792151f27cc59d
     */
    void set_dark_theme(bool dark);

    /**
     * @brief       读取左侧会话栏是否折叠
     *
     * @return      判断结果
     * @doxygen_sig_fp 10ca97cfaa28188d
     */
    bool sider_collapsed() const;
    /**
     * @brief       保存左侧会话栏折叠状态
     *
     * @param[in]   {collapsed} bool 是否折叠
     * @return      none
     * @doxygen_sig_fp 489de0180c1f7765
     */
    void set_sider_collapsed(bool collapsed);

    /**
     * @brief       读取主窗口几何信息
     *
     * @return      字节数据
     * @doxygen_sig_fp 5151f66cd5ff6e11
     */
    QByteArray window_geometry() const;
    /**
     * @brief       保存主窗口几何信息
     *
     * @param[in]   {data} const QByteArray& 数据内容
     * @return      none
     * @doxygen_sig_fp cfbb56adcd4b7f29
     */
    void set_window_geometry(const QByteArray &data);

    /**
     * @brief       读取主窗口状态
     *
     * @return      字节数据
     * @doxygen_sig_fp f1589540bc11a12f
     */
    QByteArray window_state() const;
    /**
     * @brief       保存主窗口状态
     *
     * @param[in]   {data} const QByteArray& 数据内容
     * @return      none
     * @doxygen_sig_fp 65eda79e0535ac3f
     */
    void set_window_state(const QByteArray &data);

    /**
     * @brief       读取上次打开的会话 ID
     *
     * @return      字符串结果
     * @doxygen_sig_fp 45d341129eca19cc
     */
    QString last_session_id() const;
    /**
     * @brief       保存上次打开的会话 ID
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 7defe415bb8a35b8
     */
    void set_last_session_id(const QString &id);

    /**
     * @brief       返回默认数据目录（未取到 AppDataLocation 时回退 ~/.ai_chat）
     *
     * @return      默认数据目录路径
     * @doxygen_sig_fp 7f1ddbefa9f3cb91
     */
    static QString default_data_dir();
    /**
     * @brief       判断目录是否存在且可写（用于校验自定义数据目录）
     *
     * @param[in]   {dir} const QString& 待检查目录
     * @return      是否可用
     * @doxygen_sig_fp ee087bf6f200deda
     */
    static bool check_dir_writable(const QString &dir);
    /**
     * @brief       获取并创建应用数据目录（自定义路径无效时回退默认目录）
     *
     * @return      字符串结果
     * @doxygen_sig_fp dc1a4e987bb64263
     */
    QString data_dir() const;
    /**
     * @brief       保存自定义数据目录，传入空路径时恢复默认目录
     *
     * @param[in]   {dir} const QString& 新数据目录
     * @return      none
     * @doxygen_sig_fp 4343aa5609bfd3c9
     */
    void set_data_dir(const QString &dir);
    /**
     * @brief       是否配置了自定义数据目录
     *
     * @return      判断结果
     * @doxygen_sig_fp dfef5d89bf0e17d1
     */
    bool has_custom_data_dir() const;
    /**
     * @brief       迁移会话与附件到新目录，并重写会话中的附件 localPath
     *
     * @param[in]   {old_dir} const QString& 当前数据目录
     * @param[in]   {new_dir} const QString& 新数据目录
     * @param[out]  {error} QString* 错误信息输出
     * @return      操作是否成功
     * @doxygen_sig_fp d74ef28897f601e3
     */
    static bool migrate_data_dir(const QString &old_dir, const QString &new_dir, QString *error = nullptr);
    /**
     * @brief       获取设置文件路径
     *
     * @return      字符串结果
     * @doxygen_sig_fp fc5c893798b227c3
     */
    QString settings_file_path() const;

    /**
     * @brief       将 QSettings 变更同步到磁盘
     *
     * @return      none
     * @doxygen_sig_fp 9e32d93bc2706dae
     */
    void sync();

signals:
    /**
     * @brief       设置项发生变更时发出的信号
     *
     * @return      none
     * @doxygen_sig_fp 8e24712cad12e1e2
     */
    void changed();

private:
    QSettings m_settings;
    mutable QString m_data_dir_cache;
    mutable bool m_data_dir_cached = false;
};
