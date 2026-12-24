/**
 * @file        model_provider.cpp
 * @brief       模型提供商数据模型实现：协议判断、内置目录与 JSON 序列化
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
#include "model_provider.h"

#include <QJsonArray>
#include <QtCore/qtenvironmentvariables.h>

namespace protocol {

/**
 * @brief       判断协议当前是否支持发送请求
 *
 * @param[in]   {protocol} const QString& 接入协议
 * @return      可发送返回 true
 * @doxygen_sig_fp d37aef7f3d81604f
 */
bool is_sendable(const QString &protocol)
{
    return protocol == QLatin1String(kDeepSeek) || protocol == QLatin1String(kAnthropicMessages) ||
           protocol == QLatin1String(kOpenAiCompletions);
}

/**
 * @brief       返回协议的显示名称
 *
 * @param[in]   {protocol} const QString& 接入协议
 * @return      协议显示名称
 * @doxygen_sig_fp a2e23e631d658dc9
 */
QString display_name(const QString &protocol)
{
    if (protocol == QLatin1String(kDeepSeek))
        return QStringLiteral("DeepSeek");
    if (protocol == QLatin1String(kAnthropicMessages))
        return QStringLiteral("anthropic-messages");
    if (protocol == QLatin1String(kOpenAiCompletions))
        return QStringLiteral("openai-completions");
    if (protocol == QLatin1String(kOpenAiResponses))
        return QStringLiteral("openai-responses");
    if (protocol == QLatin1String(kGoogleGenerativeAi))
        return QStringLiteral("google-generative-ai");
    return QStringLiteral("其他协议");
}

/**
 * @brief       返回高级设置中可选的协议列表
 *
 * @return      协议标识列表
 * @doxygen_sig_fp c8cbdc90679ea2cc
 */
QStringList selectable()
{
    return {QLatin1String(kAnthropicMessages), QLatin1String(kOpenAiCompletions), QLatin1String(kOpenAiResponses),
            QLatin1String(kGoogleGenerativeAi)};
}

} // namespace protocol

namespace {

/// 内置目录条目：端点与环境变量来自 chat-demo 同步的 pi-ai 目录，协议按接口形态标注
struct CatalogEntry {
    const char *id;
    const char *baseUrl;
    const char *envKey;
    const char *protocol;
};

const CatalogEntry kCatalog[] = {
    {"amazon-bedrock", "", "AWS_BEARER_TOKEN_BEDROCK", protocol::kOther},
    {"ant-ling", "https://api.ant-ling.com/v1", "ANT_LING_API_KEY", protocol::kOpenAiCompletions},
    {"anthropic", "https://api.anthropic.com", "ANTHROPIC_API_KEY", protocol::kAnthropicMessages},
    {"azure", "", "AZURE_OPENAI_API_KEY", protocol::kOther},
    {"baseten", "https://inference.baseten.co/v1", "BASETEN_API_KEY", protocol::kOpenAiCompletions},
    {"cerebras", "https://api.cerebras.ai/v1", "CEREBRAS_API_KEY", protocol::kOpenAiCompletions},
    {"cloudflare-ai-gateway", "", "CLOUDFLARE_API_KEY", protocol::kOther},
    {"cloudflare-workers-ai", "", "CLOUDFLARE_API_KEY", protocol::kOther},
    {"fireworks", "https://api.fireworks.ai/inference", "FIREWORKS_API_KEY", protocol::kOpenAiCompletions},
    {"github-copilot", "https://api.individual.githubcopilot.com", "COPILOT_GITHUB_TOKEN", protocol::kOther},
    {"google", "https://generativelanguage.googleapis.com/v1beta", "GEMINI_API_KEY", protocol::kGoogleGenerativeAi},
    {"google-ai-ultra", "https://generativelanguage.googleapis.com/v1beta", "", protocol::kGoogleGenerativeAi},
    {"google-vertex", "", "GOOGLE_CLOUD_API_KEY", protocol::kOther},
    {"groq", "https://api.groq.com/openai/v1", "GROQ_API_KEY", protocol::kOpenAiCompletions},
    {"huggingface", "https://router.huggingface.co/v1", "HF_TOKEN", protocol::kOpenAiCompletions},
    {"kimi-coding", "https://api.kimi.com/coding/v1", "KIMI_API_KEY", protocol::kOpenAiCompletions},
    {"meta", "https://api.meta.ai/v1", "META_API_KEY", protocol::kOpenAiCompletions},
    {"minimax", "https://api.minimax.io/anthropic", "MINIMAX_API_KEY", protocol::kAnthropicMessages},
    {"minimax-cn", "https://api.minimaxi.com/anthropic", "MINIMAX_CN_API_KEY", protocol::kAnthropicMessages},
    {"mistral", "https://api.mistral.ai/v1", "MISTRAL_API_KEY", protocol::kOpenAiCompletions},
    {"moonshotai", "https://api.moonshot.ai/v1", "MOONSHOT_API_KEY", protocol::kOpenAiCompletions},
    {"moonshotai-cn", "https://api.moonshot.cn/v1", "MOONSHOT_API_KEY", protocol::kOpenAiCompletions},
    {"nvidia", "https://integrate.api.nvidia.com/v1", "NVIDIA_API_KEY", protocol::kOpenAiCompletions},
    {"openai", "https://api.openai.com/v1", "OPENAI_API_KEY", protocol::kOpenAiCompletions},
    {"openai-codex", "https://chatgpt.com/backend-api", "", protocol::kOther},
    {"opencode", "", "OPENCODE_API_KEY", protocol::kOther},
    {"opencode-go", "", "OPENCODE_API_KEY", protocol::kOther},
    {"openrouter", "https://openrouter.ai/api/v1", "OPENROUTER_API_KEY", protocol::kOpenAiCompletions},
    {"qwen-token-plan", "https://token-plan.maas.qwencloudapi.com/compatible-mode/v1", "QWEN_TOKEN_PLAN_TEAM_API_KEY",
     protocol::kOpenAiCompletions},
    {"qwen-token-plan-cn", "https://token-plan.maas.qianwenaiapi.com/compatible-mode/v1",
     "QWEN_TOKEN_PLAN_TEAM_CN_API_KEY", protocol::kOpenAiCompletions},
    {"qwen-token-plan-individual", "https://token-plan.maas.qwencloudapi.com/compatible-mode/v1",
     "QWEN_TOKEN_PLAN_INDIVIDUAL_API_KEY", protocol::kOpenAiCompletions},
    {"qwen-token-plan-individual-cn", "https://token-plan.maas.qianwenaiapi.com/compatible-mode/v1",
     "QWEN_TOKEN_PLAN_INDIVIDUAL_CN_API_KEY", protocol::kOpenAiCompletions},
    {"radius", "https://radius.pi.dev/v1", "RADIUS_API_KEY", protocol::kOpenAiCompletions},
    {"together", "https://api.together.ai/v1", "TOGETHER_API_KEY", protocol::kOpenAiCompletions},
    {"typesafe", "", "TYPESAFE_API_KEY", protocol::kOther},
    {"vercel-ai-gateway", "https://ai-gateway.vercel.sh/v1", "AI_GATEWAY_API_KEY", protocol::kOpenAiCompletions},
    {"xai", "https://api.x.ai/v1", "XAI_API_KEY", protocol::kOpenAiCompletions},
    {"xiaomi", "https://api.xiaomimimo.com/v1", "XIAOMI_API_KEY", protocol::kOpenAiCompletions},
    {"xiaomi-token-plan-ams", "https://token-plan-ams.xiaomimimo.com/v1", "XIAOMI_TOKEN_PLAN_AMS_API_KEY",
     protocol::kOpenAiCompletions},
    {"xiaomi-token-plan-cn", "https://token-plan-cn.xiaomimimo.com/v1", "XIAOMI_TOKEN_PLAN_CN_API_KEY",
     protocol::kOpenAiCompletions},
    {"xiaomi-token-plan-sgp", "https://token-plan-sgp.xiaomimimo.com/v1", "XIAOMI_TOKEN_PLAN_SGP_API_KEY",
     protocol::kOpenAiCompletions},
    {"zai", "https://api.z.ai/api/coding/paas/v4", "ZAI_API_KEY", protocol::kOpenAiCompletions},
    {"zai-coding-cn", "https://open.bigmodel.cn/api/coding/paas/v4", "ZAI_CODING_CN_API_KEY",
     protocol::kOpenAiCompletions},
};

} // namespace

/**
 * @brief       返回提供商实际使用的 API Key：优先界面填写的值，否则读取内置目录的环境变量
 *
 * @param[in]   {provider} const ModelProvider& 提供商配置
 * @return      API Key，可能为空
 * @doxygen_sig_fp 74b1061d52da93da
 */
QString effective_api_key(const ModelProvider &provider)
{
    const QString key = provider.apiKey.trimmed();
    if (!key.isEmpty() || provider.envKey.isEmpty())
        return key;
    return qEnvironmentVariable(provider.envKey.toLatin1().constData()).trimmed();
}

/**
 * @brief       生成 DeepSeek 账号提供商的默认配置
 *
 * @param[in]   {baseUrl} const QString& API 根地址
 * @param[in]   {apiKey} const QString& API Key
 * @return      提供商配置
 * @doxygen_sig_fp 39beea4bc3101402
 */
ModelProvider make_deepseek_provider(const QString &baseUrl, const QString &apiKey)
{
    ModelProvider p;
    p.id = QStringLiteral("deepseek");
    p.name = QStringLiteral("DeepSeek 账号");
    p.protocol = QString::fromLatin1(protocol::kDeepSeek);
    p.baseUrl = baseUrl;
    p.apiKey = apiKey;
    p.models = {QStringLiteral("deepseek-flash"), QStringLiteral("deepseek-v4-pro")};
    return p;
}

/**
 * @brief       返回内置目录中的全部第三方提供商模板（不含 Key 与模型列表）
 *
 * @return      提供商列表
 * @doxygen_sig_fp 21ef32fce5098ee1
 */
QVector<ModelProvider> builtin_catalog()
{
    QVector<ModelProvider> list;
    for (const CatalogEntry &e : kCatalog) {
        ModelProvider p;
        p.id = QString::fromLatin1(e.id);
        p.name = p.id;
        p.protocol = QString::fromLatin1(e.protocol);
        p.baseUrl = QString::fromLatin1(e.baseUrl);
        p.envKey = QString::fromLatin1(e.envKey);
        list.append(p);
    }
    return list;
}

/**
 * @brief       将提供商序列化为 JSON 对象
 *
 * @param[in]   {provider} const ModelProvider& 提供商配置
 * @return      JSON 对象
 * @doxygen_sig_fp ba96c5d568770648
 */
QJsonObject provider_to_json(const ModelProvider &provider)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), provider.id);
    o.insert(QStringLiteral("name"), provider.name);
    o.insert(QStringLiteral("protocol"), provider.protocol);
    o.insert(QStringLiteral("baseUrl"), provider.baseUrl);
    o.insert(QStringLiteral("apiKey"), provider.apiKey);
    o.insert(QStringLiteral("envKey"), provider.envKey);
    o.insert(QStringLiteral("custom"), provider.custom);
    QJsonArray models;
    for (const QString &m : provider.models)
        models.append(m);
    o.insert(QStringLiteral("models"), models);
    return o;
}

/**
 * @brief       从 JSON 对象还原提供商配置
 *
 * @param[in]   {o} const QJsonObject& JSON 对象
 * @return      提供商配置
 * @doxygen_sig_fp 242a99c94487e615
 */
ModelProvider provider_from_json(const QJsonObject &o)
{
    ModelProvider p;
    p.id = o.value(QStringLiteral("id")).toString();
    p.name = o.value(QStringLiteral("name")).toString();
    p.protocol = o.value(QStringLiteral("protocol")).toString();
    p.baseUrl = o.value(QStringLiteral("baseUrl")).toString();
    p.apiKey = o.value(QStringLiteral("apiKey")).toString();
    p.envKey = o.value(QStringLiteral("envKey")).toString();
    p.custom = o.value(QStringLiteral("custom")).toBool();
    for (const QJsonValue &v : o.value(QStringLiteral("models")).toArray()) {
        const QString m = v.toString().trimmed();
        if (!m.isEmpty() && !p.models.contains(m))
            p.models.append(m);
    }
    return p;
}
