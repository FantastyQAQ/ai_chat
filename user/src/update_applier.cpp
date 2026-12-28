/**
 * @file        update_applier.cpp
 * @brief       更新包落地实现：路径解析、可写性检查、启动新版、清理残留
 * @author      lch
 * @version     1.0
 * @date        20261223
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261223    <td>1.0       <td>lch       <td>创建：参考现有 Qt 工程接入在线更新
 * </table>
 *
 * 为什么不再「重命名自替换」：
 *  - 老做法是把运行中的 exe 改名成 .old、再把下载的 .new 改名回原名。运行中的
 *    exe 虽然允许改名，但只要安全软件、资源管理器缩略图、云同步或备份工具
 *    短暂持有文件句柄，改名就会失败，用户最终只拿到一句报错和一个 .new 残骸；
 *  - 现在改为「按发布文件名直接落盘」（如 ai_chat_SV01.011.exe），
 *    校验通过后直接启动这个新文件并退出当前进程。整个过程完全不碰正在运行的
 *    exe，既没有改名动作，也不会被文件占用卡住；
 *  - 代价是旧版本文件会留在原目录（与历史版本并排）；新版本启动时由
 *    cleanup_old_versions() 把同目录下比当前版本旧的同系列 exe 删掉。
 */

#include "update_applier.h"

#include "app_info.h"
#include "update_manifest.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

namespace {

/// 诊断用环境变量：EVB 打包下若自动推断失败，可手动指定真实 exe 路径
const char kExePathEnvVar[] = "AI_CHAT_EXE";

/**
 * @brief 判断路径是否落在系统临时目录下
 *
 * EVB（Enigma Virtual Box）打包运行时，进程映像可能被映射到临时目录，
 * 此时 applicationFilePath() 返回的是临时文件路径而不是用户手里的 exe，
 * 需要换用别的来源推断。
 * @param path 待判断的绝对路径
 * @return 位于临时目录返回 true
 * @doxygen_sig_fp 88b18792bc66216d
 */
bool check_in_temp_dir(const QString &path)
{
    QString tempRoot = QDir::fromNativeSeparators(QDir::tempPath()).toLower();
    if (tempRoot.isEmpty())
        return false;
    // 末尾补上 /，避免 ...\Temp 误匹配 ...\Temp Tools\ 之类同前缀的目录
    tempRoot += QLatin1Char('/');
    return QDir::fromNativeSeparators(path).toLower().startsWith(tempRoot);
}

/// 旧版本 exe 被占用时重试删除的间隔（毫秒）
const int kOldVersionCleanupIntervalMs = 500;

/// 旧版本 exe 最多尝试删除的次数（约 10 秒，足够旧进程完全退出）
const int kOldVersionCleanupMaxAttempts = 20;

/**
 * @brief       取发布文件名的基础名（当前 exe 文件名去掉末尾的版本段）
 *
 * 与 get_publish_name() 的推导规则一致：如
 * ai_chat_SV01.022.exe → ai_chat；文件名里没有版本段
 * 或去掉后为空时，退回 APP_ORIGINAL_FILENAME 的基础名。
 * @return      不含版本号的基础名
 * @doxygen_sig_fp a4a86ca39eedc341
 */
QString get_publish_base_name()
{
    QString baseName = QFileInfo(UpdateApplier::get_exe_path()).completeBaseName();
    static const QRegularExpression versionSuffix(QStringLiteral("[_-]?SV\\d+\\.\\d+$"));
    baseName.remove(versionSuffix);
    if (baseName.isEmpty())
        baseName = QFileInfo(QLatin1String(APP_ORIGINAL_FILENAME)).completeBaseName();
    return baseName;
}

/**
 * @brief       尝试删除旧版本文件，删不掉的稍后重试
 *
 * 更新时新版本由旧进程启动，旧进程约 300 ms 后才退出；退出前它的 exe
 * 仍被系统占用，QFile::remove 会失败。这里先把能删的删掉，删不掉的
 * 按固定间隔重试，直到全部删除或次数用尽（超时静默放弃，不打扰用户）。
 * @param[in]   {paths} const QStringList& 待删除文件的绝对路径
 * @param[in]   {attemptsLeft} int 剩余尝试次数（含本次）
 * @return      none
 * @doxygen_sig_fp 18a350f83fdf9232
 */
void retry_remove_old_versions(const QStringList &paths, int attemptsLeft)
{
    QStringList remaining;
    for (const QString &path : paths) {
        if (QFile::exists(path) && !QFile::remove(path))
            remaining.append(path);
    }
    if (remaining.isEmpty() || attemptsLeft <= 1)
        return;

    QTimer::singleShot(kOldVersionCleanupIntervalMs, QCoreApplication::instance(),
                       [remaining, attemptsLeft]() {
                           retry_remove_old_versions(remaining, attemptsLeft - 1);
                       });
}

} // namespace

/**
 * @brief       取当前 exe 的真实路径
 *
 * 路径来源按优先级：
 *  1. 环境变量 AI_CHAT_EXE（仅诊断/救急用，正常分发不设置）；
 *  2. QCoreApplication::applicationFilePath()，且不在系统临时目录下；
 *  3. 若上一步落在临时目录（EVB 把映像映射到了临时文件），先取原始启动命令行
 *     参数 QCoreApplication::arguments().value(0)，解析为真实存在的非临时目录 .exe
 *     路径（发布文件名带版本号如 ai_chat_SV01.000.exe，不能用固定原始文件名去猜）；
 *     仍拿不到时再退回「当前工作目录 + 原始文件名」，要求存在且不在临时目录。
 *
 * 之所以要第 3 步：更新文件放错目录会让用户找不到新版程序；若命令行参数与
 * 工作目录回退都拿不到可信路径则返回 applicationFilePath()（此时落在临时目录，
 * check_exe_path_trusted() 为 false，自动更新与旧版清理都会安全跳过）。
 * @return      exe 绝对路径（正斜杠形式）；全部推断失败时返回applicationFilePath()
 * @doxygen_sig_fp d48ef81eea095933
 */
QString UpdateApplier::get_exe_path()
{
    // ① 环境变量优先，便于现场排查
    const QString override =
        QProcessEnvironment::systemEnvironment().value(QLatin1String(kExePathEnvVar)).trimmed();
    if (!override.isEmpty())
        return QDir::fromNativeSeparators(override);

    // ② 常规情况：进程映像就是用户双击的那个 exe
    const QString appPath = QDir::fromNativeSeparators(QCoreApplication::applicationFilePath());
    if (!check_in_temp_dir(appPath))
        return appPath;

    // ③ EVB 映射到临时文件：优先取原始启动命令行的可执行文件参数
    const QStringList args = QCoreApplication::arguments();
    if (!args.isEmpty()) {
        const QFileInfo argInfo(args.value(0));
        // canonicalFilePath 解析符号链接得到真实路径，文件不存在时退回绝对路径
        const QString resolved = !argInfo.canonicalFilePath().isEmpty()
                                     ? argInfo.canonicalFilePath()
                                     : argInfo.absoluteFilePath();
        const QFileInfo resolvedInfo(resolved);
        if (!resolved.isEmpty() && resolvedInfo.isFile()
            && resolvedInfo.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) == 0
            && !check_in_temp_dir(resolved)) {
            return QDir::fromNativeSeparators(resolved);
        }
    }

    // ③ 兼容回退：工作目录下的原始文件名确实存在且不在临时目录
    const QString fallback =
        QDir::fromNativeSeparators(QDir::current().filePath(QLatin1String(APP_ORIGINAL_FILENAME)));
    if (QFileInfo(fallback).isFile() && !check_in_temp_dir(fallback))
        return fallback;

    return appPath;
}

/**
 * @brief       判断当前 exe 路径是否可信（可安全用于定位落地位置）
 *
 * 若 exe 路径落在系统临时目录，说明程序经 EVB 等打包工具映射运行，
 * 这个路径随时可能被系统清理，往它旁边放新版本等于把文件写进垃圾区。
 * 这种情况下一律不自替换，改为「另存到桌面 + 手动运行」的兜底流程。
 * @return      路径可信返回 true
 * @doxygen_sig_fp a67ce74aded7fa57
 */
bool UpdateApplier::check_exe_path_trusted()
{
    return !check_in_temp_dir(get_exe_path());
}

/**
 * @brief       取 exe 所在目录
 *
 * @return      目录绝对路径（正斜杠形式）
 * @doxygen_sig_fp 874ce10be1600343
 */
QString UpdateApplier::get_exe_dir()
{
    return QFileInfo(get_exe_path()).absolutePath();
}

/**
 * @brief       判断目录是否可写
 *
 * 用「实际创建再删除一个探针文件」判断，比查文件属性可靠：
 * Program Files 下的目录属性显示可写，但普通权限实际无法创建文件。
 * @param[in]   {dirPath} const QString& 待检查的目录
 * @return      能成功创建文件返回 true
 * @doxygen_sig_fp fa6b82449b58c0bb
 */
bool UpdateApplier::check_dir_writable(const QString &dirPath)
{
    QDir dir(dirPath);
    if (!dir.exists())
        return false;

    QFile probe(dir.filePath(QStringLiteral(".update_write_probe")));
    if (!probe.open(QIODevice::WriteOnly))
        return false;
    probe.close();
    probe.remove();
    return true;
}

/**
 * @brief       生成新版本文件的正式文件名
 *
 * 以当前 exe 的文件名为基准，先去掉末尾的版本段，再拼上清单里的新版本号，
 * 例如 ai_chat_SV01.010.exe + SV01.011 → ai_chat_SV01.011.exe。
 * 这样落盘的名字与服务器上发布的文件名完全一致，用户下载后能直接认出是哪个版本。
 *
 * version 来自网络清单，虽然已验签，这里仍做一次白名单校验，
 * 防止出现路径分隔符或 .. 之类把文件写到别处。
 * @param[in]   {version} const QString& 新版本号（如 SV01.011）
 * @return      文件名；版本号不合法时返回空字符串
 * @doxygen_sig_fp 9d634a79a1ec429e
 */
QString UpdateApplier::get_publish_name(const QString &version)
{
    static const QRegularExpression validVersion(QStringLiteral("^[A-Za-z0-9._-]+$"));
    if (version.isEmpty() || !validVersion.match(version).hasMatch())
        return QString();

    // 去掉当前文件名末尾的版本段，得到不含版本号的基础名
    const QString baseName = get_publish_base_name();

    return baseName + QLatin1Char('_') + version + QStringLiteral(".exe");
}

/**
 * @brief       exe 同目录下的新版本文件路径
 *
 * 与当前 exe 放同一目录，用户升级后就在同一个文件夹里看到新旧两个版本。
 * @param[in]   {version} const QString& 新版本号
 * @return      绝对路径；版本号不合法时返回空字符串
 * @doxygen_sig_fp d2396f79ab5d8cb7
 */
QString UpdateApplier::get_publish_path(const QString &version)
{
    const QString name = get_publish_name(version);
    if (name.isEmpty())
        return QString();
    return QDir(get_exe_dir()).filePath(name);
}

/**
 * @brief       系统临时目录的下载路径
 *
 * 仅用于 exe 所在目录不可写时的兜底：先把包下载到临时目录，
 * 校验通过后再复制到桌面（同目录放不下，也不能污染目标目录）。
 * @param[in]   {version} const QString& 新版本号
 * @return      系统临时目录下的下载路径；版本号不合法时返回空字符串
 * @doxygen_sig_fp b099557eac013ed6
 */
QString UpdateApplier::get_fallback_temp_path(const QString &version)
{
    const QString name = get_publish_name(version);
    if (name.isEmpty())
        return QString();
    return QDir(QDir::tempPath()).filePath(name);
}

/**
 * @brief       桌面兜底文件路径
 *
 * 用于 exe 所在目录不可写（如 Program Files）时另存新版本，
 * 由用户关闭程序后直接运行桌面上的这个文件。
 * @param[in]   {version} const QString& 新版本号（如 SV01.011）
 * @return      桌面上的目标路径；版本号不合法时返回空字符串
 * @doxygen_sig_fp 03b17572842f26eb
 */
QString UpdateApplier::get_desktop_path(const QString &version)
{
    const QString name = get_publish_name(version);
    if (name.isEmpty())
        return QString();

    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    return QDir(desktop).filePath(name);
}

/**
 * @brief       启动已下载并校验通过的新版本
 *
 * 只做「启动 + 报告结果」，不做任何文件改名或替换：
 * 新版本是以正式文件名独立存在的完整程序，旧版本继续留在原目录，
 * 因此不存在「旧程序被占用导致改名失败」的问题。
 * 工作目录设为 exe 所在目录，与用户手动双击的行为保持一致。
 * @param[in]   {newExePath} const QString& 新版本文件绝对路径（已通过大小与 SHA256 校验）
 * @param[out]  {error} QString* 失败原因
 * @return      启动成功返回 true（成功后调用方应立即退出当前进程）
 * @doxygen_sig_fp ecb4526ee4ef7870
 */
bool UpdateApplier::start_new_version(const QString &newExePath, QString *error)
{
    if (newExePath.isEmpty() || !QFile::exists(newExePath)) {
        if (error)
            *error = QStringLiteral("未找到已下载的新版本文件");
        return false;
    }

    if (!QProcess::startDetached(newExePath, QStringList(), get_exe_dir())) {
        if (error)
            *error = QStringLiteral("新版本已下载但启动失败，请关闭本程序后手动运行：\n%1")
                         .arg(QDir::toNativeSeparators(newExePath));
        return false;
    }

    return true;
}

/**
 * @brief       启动时清理旧版替换方案留下的残留文件
 *
 * 必须在构建界面之前调用（main.cpp 里越早越好）。
 * 现行方案不再产生 .old / .new，这里只为兼容老版本可能留下的残骸：
 *  - .old 存在且正式 exe 也在 → 上次替换已完成，删掉 .old；
 *  - .old 存在但正式 exe 不在 → 上次替换中途失败或断电，把 .old 改回原名；
 *  - 同目录的 .new 与临时目录的 .new → 上次下载未完成，直接删除。
 *
 * 删除失败一律忽略：文件可能仍被安全软件占用，下次启动会再试。
 * @return      none
 * @doxygen_sig_fp 720012e055db45d2
 */
void UpdateApplier::cleanup_leftovers()
{
    const QString exePath = get_exe_path();
    const QString oldPath = exePath + QStringLiteral(".old");

    if (QFile::exists(oldPath)) {
        if (QFile::exists(exePath)) {
            QFile::remove(oldPath);
        } else {
            // 正式 exe 不见了，说明替换过程被打断，恢复旧版优先
            QFile::rename(oldPath, exePath);
        }
    }

    // 同目录与临时目录的残留下载文件都清掉（老版本以 .new 结尾）
    QFile::remove(exePath + QStringLiteral(".new"));
    QFile::remove(QDir(QDir::tempPath())
                      .filePath(QLatin1String(APP_ORIGINAL_FILENAME) + QStringLiteral(".new")));
}

/**
 * @brief       启动时清理程序目录里比当前版本旧的同系列 exe
 *
 * 在线更新采用「新版本按发布文件名独立落盘并直接启动」的方式，旧版本 exe
 * 不会自己消失。新版本启动后由这里把同目录下形如
 * <基础名>_SV<主>.<序>.exe 且版本严格低于 APP_VERSION 的旧程序删掉。
 * 旧进程刚被新进程拉起，退出前仍占用着旧 exe，删不掉的部分交给
 * retry_remove_old_versions() 在后台重试，不阻塞本进程启动。
 *
 * 安全边界：只动同目录、同基础名、带版本号且严格更旧的 exe；当前正在
 * 运行的文件、不低于当前版本的文件（如用户另存的新版）一律不动；
 * exe 路径不可信（EVB 把映像映射到临时目录）时不执行，避免误删临时文件。
 * @return      none
 * @doxygen_sig_fp 748422fd7639db1e
 */
void UpdateApplier::cleanup_old_versions()
{
    // 没有事件循环（无法延时重试）或 exe 路径不可信（EVB 临时目录）时不做
    if (!QCoreApplication::instance() || !check_exe_path_trusted())
        return;

    int curMajor = 0;
    int curMinor = 0;
    if (!parse_version(QString::fromLatin1(APP_VERSION), &curMajor, &curMinor))
        return;

    const QFileInfo currentInfo(get_exe_path());
    const QString dirPath = currentInfo.absolutePath();
    const QString baseName = get_publish_base_name();

    // 只匹配与发布命名一致的旧版文件：<基础名>_SV<主>.<序>.exe
    const QRegularExpression oldNameRe(
        QStringLiteral("^%1_SV(\\d+)\\.(\\d+)\\.exe$")
            .arg(QRegularExpression::escape(baseName)),
        QRegularExpression::CaseInsensitiveOption);

    QStringList oldPaths;
    const QFileInfoList entries =
        QDir(dirPath).entryInfoList(QDir::Files | QDir::NoSymLinks);
    for (const QFileInfo &entry : entries) {
        // 当前正在运行的 exe 不删（哪怕文件名里的版本低于 APP_VERSION）
        if (entry.fileName().compare(currentInfo.fileName(), Qt::CaseInsensitive) == 0)
            continue;

        const QRegularExpressionMatch match = oldNameRe.match(entry.fileName());
        if (!match.hasMatch())
            continue;

        const int major = match.captured(1).toInt();
        const int minor = match.captured(2).toInt();
        // 版本不低于当前版本的不删：可能是用户自己另存的新版
        if (major > curMajor || (major == curMajor && minor >= curMinor))
            continue;

        oldPaths.append(entry.absoluteFilePath());
    }

    if (!oldPaths.isEmpty())
        retry_remove_old_versions(oldPaths, kOldVersionCleanupMaxAttempts);
}

/**
 * @brief       把下载好的新版本另存到桌面（不可写目录兜底）
 *
 * exe 所在目录不可写时无法把新版本放到程序旁边：新版本先下载到系统临时目录，
 * 校验通过后复制到桌面（保持正式文件名），用户关闭本程序后直接运行即可。
 * @param[in]   {sourcePath} const QString& 已校验的新版本文件路径
 * @param[in]   {version} const QString& 新版本号
 * @param[out]  {outPath} QString* 另存后的桌面文件路径
 * @param[out]  {error} QString* 失败原因
 * @return      另存成功返回 true
 * @doxygen_sig_fp 6b8be0a6737026c8
 */
bool UpdateApplier::save_to_desktop(const QString &sourcePath, const QString &version,
                                    QString *outPath, QString *error)
{
    const QString desktopPath = get_desktop_path(version);
    if (desktopPath.isEmpty()) {
        if (error)
            *error = QStringLiteral("版本号不合法，无法确定新版本文件名");
        return false;
    }

    if (!QFile::exists(sourcePath)) {
        if (error)
            *error = QStringLiteral("未找到已下载的新版本文件");
        return false;
    }

    // 桌面已有同名旧文件时先删掉：QFile::copy 不会覆盖已存在的目标
    if (QFile::exists(desktopPath) && !QFile::remove(desktopPath)) {
        if (error)
            *error = QStringLiteral("桌面上的同名旧文件无法删除，请先手动移除");
        return false;
    }

    if (!QFile::copy(sourcePath, desktopPath)) {
        if (error)
            *error = QStringLiteral("复制到桌面失败，请检查桌面目录权限");
        return false;
    }

    // 复制完成后临时文件就没有用了，删掉避免临时目录一直堆版本
    QFile::remove(sourcePath);

    if (outPath)
        *outPath = desktopPath;
    return true;
}
