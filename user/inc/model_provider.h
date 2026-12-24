/**
 * @file        model_provider.h
 * @brief       模型提供商数据模型：接入协议、DeepSeek 账号、内置目录与用户自定义 API 的配置结构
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

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

/// 接入协议标识，与 deepseek-harness 的 API 协议名保持一致
namespace protocol {
constexpr char kDeepSeek[] = "deepseek";
constexpr char kAnthropicMessages[] = "anthropic-messages";
constexpr char kOpenAiCompletions[] = "openai-completions";
constexpr char kOpenAiResponses[] = "openai-responses";
constexpr char kGoogleGenerativeAi[] = "google-generative-ai";
constexpr char kOther[] = "other";

/**
 * @brief       当前版本能否发送请求；openai-responses、google-generative-ai 与 other 仅可配置
 *
 * @param[in]   {protocol} const QString& 接入协议
 * @return      可发送返回 true
 * @doxygen_sig_fp d37aef7f3d81604f
 */
bool is_sendable(const QString &protocol);
/**
 * @brief       界面中展示的协议名称
 *
 * @param[in]   {protocol} const QString& 接入协议
 * @return      协议显示名称
 * @doxygen_sig_fp a2e23e631d658dc9
 */
QString display_name(const QString &protocol);
/**
 * @brief       高级设置中可选的协议列表
 *
 * @return      协议标识列表
 * @doxygen_sig_fp c8cbdc90679ea2cc
 */
QStringList selectable();
} // namespace protocol

/// 一个模型提供商：DeepSeek 账号、内置目录条目或用户自定义 API
struct ModelProvider {
    QString id;                 // 唯一标识：deepseek、内置目录 ID 或 custom-<uuid>
    QString name;               // 显示名称
    QString protocol;           // 接入协议，见 protocol 命名空间
    QString baseUrl;            // API 根地址
    QString apiKey;             // API Key（明文保存在本机配置文件）
    QString envKey;             // 内置目录的环境变量名，Key 为空时提示使用
    bool custom = false;        // 是否为用户自定义提供商
    QStringList models;         // 可用模型 ID 列表
};

/**
 * @brief       返回提供商实际使用的 API Key：优先界面填写的值，否则读取内置目录的环境变量
 *
 * @param[in]   {provider} const ModelProvider& 提供商配置
 * @return      字符串结果
 * @doxygen_sig_fp 74b1061d52da93da
 */
QString effective_api_key(const ModelProvider &provider);

/**
 * @brief       生成 DeepSeek 账号提供商的默认配置
 *
 * @param[in]   {baseUrl} const QString& API 根地址
 * @param[in]   {apiKey} const QString& API Key
 * @return      提供商配置
 * @doxygen_sig_fp 39beea4bc3101402
 */
ModelProvider make_deepseek_provider(const QString &baseUrl, const QString &apiKey);

/**
 * @brief       返回内置目录中的全部第三方提供商模板（不含 Key 与模型列表）
 *
 * @return      提供商列表
 * @doxygen_sig_fp 21ef32fce5098ee1
 */
QVector<ModelProvider> builtin_catalog();

/**
 * @brief       将提供商序列化为 JSON 对象
 *
 * @param[in]   {provider} const ModelProvider& 提供商配置
 * @return      JSON 对象
 * @doxygen_sig_fp ba96c5d568770648
 */
QJsonObject provider_to_json(const ModelProvider &provider);

/**
 * @brief       从 JSON 对象还原提供商配置
 *
 * @param[in]   {o} const QJsonObject& JSON 对象
 * @return      提供商配置
 * @doxygen_sig_fp 242a99c94487e615
 */
ModelProvider provider_from_json(const QJsonObject &o);
