/**
 * @file        app_settings.cpp
 * @brief       应用设置封装实现：QSettings INI 读写与变更通知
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
#include "app_settings.h"

#include "app_info.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QUuid>

namespace {

/**
 * @brief       路径比较使用的大小写敏感规则（Windows 不区分大小写）
 *
 * @return      比较规则
 * @doxygen_sig_fp 81562750ee0478b7
 */
Qt::CaseSensitivity path_case_sensitivity()
{
#ifdef Q_OS_WIN
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

/**
 * @brief       将路径转换为统一的正斜杠规范形式
 *
 * @param[in]   {path} const QString& 原始路径
 * @return      规范路径
 * @doxygen_sig_fp 62c8bbb2081b261f
 */
QString normalize_path(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty())
        return QString();
    return QDir::cleanPath(QDir::fromNativeSeparators(trimmed));
}

/**
 * @brief       判断两个路径是否指向同一目录
 *
 * @param[in]   {a} const QString& 路径 A
 * @param[in]   {b} const QString& 路径 B
 * @return      是否相同
 * @doxygen_sig_fp 5b8f001a5faf4805
 */
bool check_same_path(const QString &a, const QString &b)
{
    return normalize_path(a).compare(normalize_path(b), path_case_sensitivity()) == 0;
}

/**
 * @brief       判断 child 是否位于 parent 目录内部
 *
 * @param[in]   {child} const QString& 子路径
 * @param[in]   {parent} const QString& 父目录
 * @return      是否位于内部
 * @doxygen_sig_fp 4064c25d5f1b333e
 */
bool check_path_inside(const QString &child, const QString &parent)
{
    const QString c = normalize_path(child);
    const QString p = normalize_path(parent);
    if (c.size() <= p.size())
        return false;
    if (!c.startsWith(p, path_case_sensitivity()))
        return false;
    if (p.endsWith(QLatin1Char('/')))
        return true;
    return c.at(p.size()) == QLatin1Char('/');
}

/**
 * @brief       递归复制目录内容到目标目录，目标存在同名文件时覆盖
 *
 * @param[in]   {srcDir} const QString& 源目录
 * @param[in]   {dstDir} const QString& 目标目录
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp 25f52ca424327776
 */
bool copy_directory(const QString &srcDir, const QString &dstDir, QString *error)
{
    QDir src(srcDir);
    if (!src.exists())
        return true;
    if (!QDir().mkpath(dstDir)) {
        if (error)
            *error = QStringLiteral("无法创建目标目录：%1").arg(QDir::toNativeSeparators(dstDir));
        return false;
    }
    const QFileInfoList entries =
        src.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo &fi : entries) {
        const QString dst = QDir(dstDir).filePath(fi.fileName());
        if (fi.isDir()) {
            if (!copy_directory(fi.absoluteFilePath(), dst, error))
                return false;
            continue;
        }
        if (QFileInfo::exists(dst) && !QFile::remove(dst)) {
            if (error)
                *error = QStringLiteral("无法覆盖目标文件：%1").arg(QDir::toNativeSeparators(dst));
            return false;
        }
        if (!QFile::copy(fi.absoluteFilePath(), dst)) {
            if (error)
                *error = QStringLiteral("复制文件失败：%1").arg(QDir::toNativeSeparators(fi.absoluteFilePath()));
            return false;
        }
    }
    return true;
}

/**
 * @brief       将附件本地路径中的旧数据目录前缀替换为新目录前缀
 *
 * @param[in]   {localPath} const QString& 附件保存路径
 * @param[in]   {oldDir} const QString& 旧数据目录
 * @param[in]   {newDir} const QString& 新数据目录
 * @return      重写后的路径（不属于旧数据目录时原样返回）
 * @doxygen_sig_fp 15f6a8c9ebda8bbe
 */
QString rewrite_local_path(const QString &localPath, const QString &oldDir, const QString &newDir)
{
    if (localPath.trimmed().isEmpty())
        return localPath;
    const QString norm = normalize_path(localPath);
    if (!QFileInfo(norm).isAbsolute())
        return localPath;
    const QString oldAttachments = normalize_path(QDir(oldDir).filePath(QStringLiteral("attachments")));
    if (!norm.startsWith(oldAttachments, path_case_sensitivity()))
        return localPath;
    if (norm.size() > oldAttachments.size() && norm.at(oldAttachments.size()) != QLatin1Char('/'))
        return localPath;
    const QString relative = norm.mid(oldAttachments.size());
    const QString newAttachments = normalize_path(QDir(newDir).filePath(QStringLiteral("attachments")));
    return newAttachments + relative;
}

/**
 * @brief       重写单个会话 JSON 文件中的附件 localPath
 *
 * @param[in]   {filePath} const QString& 会话 JSON 文件路径
 * @param[in]   {oldDir} const QString& 旧数据目录
 * @param[in]   {newDir} const QString& 新数据目录
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp c54eb2dd4f50f9bf
 */
bool rewrite_session_file(const QString &filePath, const QString &oldDir, const QString &newDir, QString *error)
{
    QFile in(filePath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("读取会话文件失败：%1").arg(QDir::toNativeSeparators(filePath));
        return false;
    }
    const QByteArray raw = in.readAll();
    in.close();

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return true;

    QJsonObject root = doc.object();
    QJsonArray messages = root.value(QStringLiteral("messages")).toArray();
    bool changed = false;
    for (int i = 0; i < messages.size(); ++i) {
        QJsonObject message = messages.at(i).toObject();
        QJsonArray attachments = message.value(QStringLiteral("attachments")).toArray();
        bool messageChanged = false;
        for (int j = 0; j < attachments.size(); ++j) {
            QJsonObject attachment = attachments.at(j).toObject();
            const QString localPath = attachment.value(QStringLiteral("localPath")).toString();
            const QString rewritten = rewrite_local_path(localPath, oldDir, newDir);
            if (rewritten != localPath) {
                attachment.insert(QStringLiteral("localPath"), rewritten);
                attachments.replace(j, attachment);
                messageChanged = true;
            }
        }
        if (messageChanged) {
            message.insert(QStringLiteral("attachments"), attachments);
            messages.replace(i, message);
            changed = true;
        }
    }
    if (!changed)
        return true;

    root.insert(QStringLiteral("messages"), messages);
    const QByteArray data = QJsonDocument(root).toJson(QJsonDocument::Indented);
    QSaveFile out(filePath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error)
            *error = out.errorString();
        return false;
    }
    if (out.write(data) != data.size()) {
        if (error)
            *error = out.errorString();
        out.cancelWriting();
        return false;
    }
    if (!out.commit()) {
        if (error)
            *error = out.errorString();
        return false;
    }
    return true;
}

/**
 * @brief       重写会话目录下全部 JSON 文件中的附件路径
 *
 * @param[in]   {sessionsDir} const QString& 会话目录
 * @param[in]   {oldDir} const QString& 旧数据目录
 * @param[in]   {newDir} const QString& 新数据目录
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp 352090a231078982
 */
bool rewrite_sessions_dir(const QString &sessionsDir, const QString &oldDir, const QString &newDir, QString *error)
{
    QDir dir(sessionsDir);
    if (!dir.exists())
        return true;
    const QFileInfoList files = dir.entryInfoList(QStringList() << QStringLiteral("*.json"), QDir::Files);
    for (const QFileInfo &fi : files) {
        if (!rewrite_session_file(fi.absoluteFilePath(), oldDir, newDir, error))
            return false;
    }
    return true;
}

} // namespace

/**
 * @brief       构造应用设置对象
 *
 * @param[in]   {parent} QObject* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp f82f11a0335e0762
 */
AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
    , m_settings(QSettings::IniFormat, QSettings::UserScope,
                 QString::fromLatin1(APP_ORG_NAME), QString::fromLatin1(APP_NAME))
{
}

/**
 * @brief       读取已保存的 API Key
 *
 * @return      字符串结果
 * @doxygen_sig_fp f663a1a165bbb75f
 */
QString AppSettings::api_key() const
{
    return provider(QStringLiteral("deepseek")).apiKey;
}

/**
 * @brief       保存 API Key 并发出变更信号
 *
 * @param[in]   {key} const QString& API Key
 * @return      none
 * @doxygen_sig_fp 7416e38892aea2c4
 */
void AppSettings::set_api_key(const QString &key)
{
    QVector<ModelProvider> list = providers();
    for (ModelProvider &p : list) {
        if (p.id == QLatin1String("deepseek"))
            p.apiKey = key.trimmed();
    }
    set_providers(list);
}

/**
 * @brief       读取 API 根地址（未设置时用默认值）
 *
 * @return      字符串结果
 * @doxygen_sig_fp a50360c61d4d51da
 */
QString AppSettings::base_url() const
{
    const QString v = provider(QStringLiteral("deepseek")).baseUrl.trimmed();
    return v.isEmpty() ? QString::fromLatin1(APP_DEFAULT_BASE_URL) : v;
}

/**
 * @brief       保存 API 根地址并发出变更信号
 *
 * @param[in]   {url} const QString& 请求地址
 * @return      none
 * @doxygen_sig_fp df4e05cae75c8f1a
 */
void AppSettings::set_base_url(const QString &url)
{
    QVector<ModelProvider> list = providers();
    for (ModelProvider &p : list) {
        if (p.id == QLatin1String("deepseek"))
            p.baseUrl = url.trimmed();
    }
    set_providers(list);
}

/**
 * @brief       读取全部模型提供商；未保存过列表时补入默认 DeepSeek 账号并迁移旧版单个 Key
 *
 * @return      提供商列表
 * @doxygen_sig_fp ab808bcf2a4b4a8b
 */
QVector<ModelProvider> AppSettings::providers() const
{
    const QString stored = m_settings.value(QStringLiteral("models/providers")).toString();
    // 仅在从未保存过提供商列表（首次启动或从旧版升级）时创建默认 DeepSeek 账号；
    // 用户删除 DeepSeek 后仍会写入 models/providers（可能是空数组），不能按“缺少 deepseek”重新补回
    if (stored.isEmpty()) {
        const QString key = m_settings.value(QStringLiteral("api/key")).toString().trimmed();
        const QString base = m_settings.value(QStringLiteral("api/base_url")).toString().trimmed();
        return {make_deepseek_provider(base.isEmpty() ? QString::fromLatin1(APP_DEFAULT_BASE_URL) : base, key)};
    }

    QVector<ModelProvider> list;
    const QJsonArray arr = QJsonDocument::fromJson(stored.toUtf8()).array();
    for (const QJsonValue &v : arr)
        list.append(provider_from_json(v.toObject()));
    return list;
}

/**
 * @brief       保存全部模型提供商（清理旧版单 Key 字段）并发出变更信号
 *
 * @param[in]   {list} const QVector<ModelProvider>& 提供商列表
 * @return      none
 * @doxygen_sig_fp 9daf82386987b8e5
 */
void AppSettings::set_providers(const QVector<ModelProvider> &list)
{
    QJsonArray arr;
    for (const ModelProvider &p : list)
        arr.append(provider_to_json(p));
    m_settings.setValue(QStringLiteral("models/providers"),
                        QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    // 旧版单 Key 字段已迁移到提供商列表，保存时清理，避免删除 DeepSeek 后仍在配置文件中残留明文密钥
    m_settings.remove(QStringLiteral("api/key"));
    m_settings.remove(QStringLiteral("api/base_url"));
    emit changed();
}

/**
 * @brief       按 ID 读取提供商，不存在时返回空配置
 *
 * @param[in]   {id} const QString& 提供商 ID
 * @return      提供商配置
 * @doxygen_sig_fp c4bb93150f995905
 */
ModelProvider AppSettings::provider(const QString &id) const
{
    for (const ModelProvider &p : providers()) {
        if (p.id == id)
            return p;
    }
    return ModelProvider();
}

/**
 * @brief       读取当前选中的提供商 ID
 *
 * @return      字符串结果
 * @doxygen_sig_fp 7635c88420454c35
 */
QString AppSettings::selected_provider_id() const
{
    const QString v = m_settings.value(QStringLiteral("selected/provider")).toString().trimmed();
    return v.isEmpty() ? QStringLiteral("deepseek") : v;
}

/**
 * @brief       读取当前选中的模型 ID（未设置时取所选提供商的第一个模型）
 *
 * @return      字符串结果
 * @doxygen_sig_fp 6761a18bb5653351
 */
QString AppSettings::selected_model() const
{
    const QString v = m_settings.value(QStringLiteral("selected/model")).toString().trimmed();
    if (!v.isEmpty())
        return v;
    const ModelProvider p = provider(selected_provider_id());
    return p.models.isEmpty() ? QString::fromLatin1(APP_DEFAULT_MODEL) : p.models.first();
}

/**
 * @brief       保存当前选中的提供商与模型并发出变更信号
 *
 * @param[in]   {providerId} const QString& 提供商 ID
 * @param[in]   {model} const QString& 模型 ID
 * @return      none
 * @doxygen_sig_fp cf27112935b36dd4
 */
void AppSettings::set_selected_model(const QString &providerId, const QString &model)
{
    m_settings.setValue(QStringLiteral("selected/provider"), providerId.trimmed());
    m_settings.setValue(QStringLiteral("selected/model"), model.trimmed());
    emit changed();
}

/**
 * @brief       读取默认是否开启深度思考
 *
 * @return      判断结果
 * @doxygen_sig_fp b289ecf14054183b
 */
bool AppSettings::thinking_default() const
{
    return m_settings.value(QStringLiteral("thinking"), true).toBool();
}

/**
 * @brief       保存深度思考默认开关
 *
 * @param[in]   {enabled} bool 是否启用
 * @return      none
 * @doxygen_sig_fp 482f05fda7332c4c
 */
void AppSettings::set_thinking_default(bool enabled)
{
    m_settings.setValue(QStringLiteral("thinking"), enabled);
    emit changed();
}

/**
 * @brief       读取默认是否开启联网搜索
 *
 * @return      判断结果
 * @doxygen_sig_fp be77b1ec787e71f1
 */
bool AppSettings::search_default() const
{
    return m_settings.value(QStringLiteral("search"), false).toBool();
}

/**
 * @brief       保存联网搜索默认开关
 *
 * @param[in]   {enabled} bool 是否启用
 * @return      none
 * @doxygen_sig_fp f45431f4776159e3
 */
void AppSettings::set_search_default(bool enabled)
{
    m_settings.setValue(QStringLiteral("search"), enabled);
    emit changed();
}

/**
 * @brief       读取最大输出 Token 数（0 表示未设置）
 *
 * @return      整数结果
 * @doxygen_sig_fp 843b01cac367a887
 */
int AppSettings::max_tokens() const
{
    bool ok = false;
    const int v = m_settings.value(QStringLiteral("max_tokens"), 0).toInt(&ok);
    return (ok && v > 0) ? v : 0;
}

/**
 * @brief       保存最大输出 Token 数
 *
 * @param[in]   {value} int 设置值
 * @return      none
 * @doxygen_sig_fp c978c7c68211996c
 */
void AppSettings::set_max_tokens(int value)
{
    m_settings.setValue(QStringLiteral("max_tokens"), value > 0 ? value : 0);
    emit changed();
}

/**
 * @brief       读取是否使用深色主题
 *
 * @return      深色返回 true
 * @doxygen_sig_fp bf72f6522d47ed80
 */
bool AppSettings::dark_theme() const
{
    return m_settings.value(QStringLiteral("theme/dark"), false).toBool();
}

/**
 * @brief       保存是否使用深色主题并发出变更信号
 *
 * @param[in]   {dark} bool 是否深色
 * @return      none
 * @doxygen_sig_fp cb74312f2f388118
 */
void AppSettings::set_dark_theme(bool dark)
{
    m_settings.setValue(QStringLiteral("theme/dark"), dark);
    emit changed();
}

/**
 * @brief       读取左侧会话栏是否折叠
 *
 * @return      判断结果
 * @doxygen_sig_fp fa14673ebef0d303
 */
bool AppSettings::sider_collapsed() const
{
    return m_settings.value(QStringLiteral("sider/collapsed"), false).toBool();
}

/**
 * @brief       保存左侧会话栏折叠状态
 *
 * @param[in]   {collapsed} bool 是否折叠
 * @return      none
 * @doxygen_sig_fp 93bae3f22dd2bc50
 */
void AppSettings::set_sider_collapsed(bool collapsed)
{
    m_settings.setValue(QStringLiteral("sider/collapsed"), collapsed);
    emit changed();
}

/**
 * @brief       读取主窗口几何信息
 *
 * @return      字节数据
 * @doxygen_sig_fp 9da1a95275ed9537
 */
QByteArray AppSettings::window_geometry() const
{
    return m_settings.value(QStringLiteral("window/geometry")).toByteArray();
}

/**
 * @brief       保存主窗口几何信息
 *
 * @param[in]   {data} const QByteArray& 数据内容
 * @return      none
 * @doxygen_sig_fp 85ef3abcd679287f
 */
void AppSettings::set_window_geometry(const QByteArray &data)
{
    m_settings.setValue(QStringLiteral("window/geometry"), data);
}

/**
 * @brief       读取主窗口状态
 *
 * @return      字节数据
 * @doxygen_sig_fp f2bcabbb19bdba72
 */
QByteArray AppSettings::window_state() const
{
    return m_settings.value(QStringLiteral("window/state")).toByteArray();
}

/**
 * @brief       保存主窗口状态
 *
 * @param[in]   {data} const QByteArray& 数据内容
 * @return      none
 * @doxygen_sig_fp 2a52dba2b93653a1
 */
void AppSettings::set_window_state(const QByteArray &data)
{
    m_settings.setValue(QStringLiteral("window/state"), data);
}

/**
 * @brief       读取上次打开的会话 ID
 *
 * @return      字符串结果
 * @doxygen_sig_fp 35685ee852b8f6c7
 */
QString AppSettings::last_session_id() const
{
    return m_settings.value(QStringLiteral("session/last")).toString();
}

/**
 * @brief       保存上次打开的会话 ID
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp 29d89388ab6e6dc9
 */
void AppSettings::set_last_session_id(const QString &id)
{
    m_settings.setValue(QStringLiteral("session/last"), id);
}

/**
 * @brief       返回默认数据目录（未取到 AppDataLocation 时回退 ~/.ai_chat）
 *
 * @return      默认数据目录路径
 * @doxygen_sig_fp 44710fdce30912d4
 */
QString AppSettings::default_data_dir()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (dir.isEmpty())
        dir = QDir::homePath() + QStringLiteral("/.ai_chat");
    return normalize_path(dir);
}

/**
 * @brief       判断目录是否存在且可写，目录不存在时尝试创建
 *
 * @param[in]   {dir} const QString& 待检查目录
 * @return      是否可用
 * @doxygen_sig_fp 5056df4f69e8c614
 */
bool AppSettings::check_dir_writable(const QString &dir)
{
    const QString path = normalize_path(dir);
    if (path.isEmpty() || QDir(path).isRoot())
        return false;
    const QFileInfo info(path);
    if (!info.isAbsolute())
        return false;
    if (info.exists() && !info.isDir())
        return false;
    if (!info.exists() && !QDir().mkpath(path))
        return false;
    QTemporaryFile probe(QDir(path).filePath(QStringLiteral(".write_test_XXXXXX")));
    if (!probe.open())
        return false;
    probe.close();
    return true;
}

/**
 * @brief       获取并创建应用数据目录（自定义路径无效时回退默认目录）
 *
 * @return      字符串结果
 * @doxygen_sig_fp 4d926a3deabe7fe8
 */
QString AppSettings::data_dir() const
{
    if (!m_data_dir_cached) {
        const QString custom = m_settings.value(QStringLiteral("storage/data_dir")).toString().trimmed();
        if (!custom.isEmpty() && check_dir_writable(custom))
            m_data_dir_cache = normalize_path(custom);
        else
            m_data_dir_cache = default_data_dir();
        m_data_dir_cached = true;
    }
    QDir().mkpath(m_data_dir_cache);
    return m_data_dir_cache;
}

/**
 * @brief       保存自定义数据目录，传入空路径时恢复默认目录
 *
 * @param[in]   {dir} const QString& 新数据目录
 * @return      none
 * @doxygen_sig_fp 65917c0d2787080a
 */
void AppSettings::set_data_dir(const QString &dir)
{
    const QString trimmed = dir.trimmed();
    if (trimmed.isEmpty())
        m_settings.remove(QStringLiteral("storage/data_dir"));
    else
        m_settings.setValue(QStringLiteral("storage/data_dir"), normalize_path(trimmed));
    m_data_dir_cached = false;
    emit changed();
}

/**
 * @brief       是否配置了自定义数据目录
 *
 * @return      判断结果
 * @doxygen_sig_fp d83546413473c5f6
 */
bool AppSettings::has_custom_data_dir() const
{
    return !m_settings.value(QStringLiteral("storage/data_dir")).toString().trimmed().isEmpty();
}

/**
 * @brief       迁移会话与附件到新目录，并重写会话中的附件 localPath
 *
 * @param[in]   {old_dir} const QString& 当前数据目录
 * @param[in]   {new_dir} const QString& 新数据目录
 * @param[out]  {error} QString* 错误信息输出
 * @return      操作是否成功
 * @doxygen_sig_fp e5e636f9fd555ce0
 */
bool AppSettings::migrate_data_dir(const QString &old_dir, const QString &new_dir, QString *error)
{
    const QString oldPath = normalize_path(old_dir);
    const QString newPath = normalize_path(new_dir);
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };

    if (newPath.isEmpty() || !QFileInfo(newPath).isAbsolute())
        return fail(QStringLiteral("请选择有效的绝对路径作为数据目录"));
    if (QDir(newPath).isRoot())
        return fail(QStringLiteral("不能选择磁盘根目录作为数据目录"));
    if (!oldPath.isEmpty() && check_same_path(oldPath, newPath))
        return fail(QStringLiteral("新数据目录与当前数据目录相同"));
    if (!oldPath.isEmpty() && (check_path_inside(newPath, oldPath) || check_path_inside(oldPath, newPath)))
        return fail(QStringLiteral("新数据目录不能位于当前数据目录内，也不能包含当前数据目录"));

    const QFileInfo newInfo(newPath);
    if (newInfo.exists() && !newInfo.isDir())
        return fail(QStringLiteral("目标路径不是目录：%1").arg(QDir::toNativeSeparators(newPath)));
    const bool newExisted = newInfo.exists();
    for (const QString &name : {QStringLiteral("sessions"), QStringLiteral("attachments")}) {
        const QDir subDir(QDir(newPath).filePath(name));
        if (subDir.exists()
            && !subDir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System).isEmpty())
            return fail(QStringLiteral("目标目录已包含 %1 数据，请选择空目录或其他目录").arg(name));
    }
    if (!check_dir_writable(newPath))
        return fail(QStringLiteral("目标目录不可写：%1").arg(QDir::toNativeSeparators(newPath)));

    const QFileInfo oldInfo(oldPath);
    if (oldPath.isEmpty() || !oldInfo.exists() || !oldInfo.isDir()) {
        QDir().mkpath(newPath);
        return true;
    }

    const QString backupPath =
        oldPath + QStringLiteral(".bak-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir dir;
    if (!dir.rename(oldPath, backupPath)) {
        if (!newExisted)
            QDir(newPath).removeRecursively();
        return fail(QStringLiteral("无法备份当前数据目录，请关闭占用文件的程序后重试"));
    }

    QString copyError;
    bool ok = copy_directory(backupPath, newPath, &copyError);
    if (ok)
        ok = rewrite_sessions_dir(QDir(newPath).filePath(QStringLiteral("sessions")), oldPath, newPath, &copyError);

    if (!ok) {
        const QString newSessions = QDir(newPath).filePath(QStringLiteral("sessions"));
        const QString newAttachments = QDir(newPath).filePath(QStringLiteral("attachments"));
        if (newExisted) {
            QDir(newSessions).removeRecursively();
            QDir(newAttachments).removeRecursively();
        } else {
            QDir(newPath).removeRecursively();
        }
        dir.rename(backupPath, oldPath);
        return fail(copyError.isEmpty() ? QStringLiteral("迁移数据失败，已恢复原数据目录") : copyError);
    }

    QDir(backupPath).removeRecursively();
    return true;
}

/**
 * @brief       获取设置文件路径
 *
 * @return      字符串结果
 * @doxygen_sig_fp 88ec5a0dc80eee79
 */
QString AppSettings::settings_file_path() const
{
    return m_settings.fileName();
}

/**
 * @brief       将 QSettings 变更同步到磁盘
 *
 * @return      none
 * @doxygen_sig_fp 0c7db478d02c18d8
 */
void AppSettings::sync()
{
    m_settings.sync();
}