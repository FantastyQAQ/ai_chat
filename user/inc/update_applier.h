/**
 * @file        update_applier.h
 * @brief       更新包落地接口：路径解析、可写性检查与启动新版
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
 */
#pragma once

#include <QString>

/// @brief 更新包落地：路径解析、可写性检查、启动新版、清理残留
class UpdateApplier
{
public:
    /**
     * @brief       当前 exe 所在目录（EVB 打包下也用于定位真实文件）
     *
     * @return      目录绝对路径（正斜杠形式）
     * @doxygen_sig_fp 2efe343d3c97d134
     */
    static QString get_exe_dir();

    /**
     * @brief       当前 exe 的真实路径
     *
     * @return      exe 绝对路径（正斜杠形式）；全部推断失败时返回applicationFilePath()
     * @doxygen_sig_fp 20f515b884bc9a00
     */
    static QString get_exe_path();

    /**
     * @brief       当前 exe 路径是否可信（EVB 打包下可能指向临时文件）
     *
     * @return      路径可信返回 true
     * @doxygen_sig_fp 527d7774f1e37106
     */
    static bool check_exe_path_trusted();

    /**
     * @brief       目录是否可写（不可写时走「另存到桌面」兜底）
     *
     * @param[in]   {dirPath} const QString& 待检查的目录
     * @return      能成功创建文件返回 true
     * @doxygen_sig_fp bd88b139b874c35a
     */
    static bool check_dir_writable(const QString &dirPath);

    /**
     * @brief       新版本文件的正式文件名（与服务器上发布的文件名一致）
     *
     * @param[in]   {version} const QString& 新版本号（如 SV01.011）
     * @return      文件名；版本号不合法时返回空字符串
     * @doxygen_sig_fp d96f97c203f2326a
     */
    static QString get_publish_name(const QString &version);

    /**
     * @brief       exe 同目录下的新版本文件路径
     *
     * @param[in]   {version} const QString& 新版本号
     * @return      绝对路径；版本号不合法时返回空字符串
     * @doxygen_sig_fp 303f4d6bca57250e
     */
    static QString get_publish_path(const QString &version);

    /**
     * @brief       系统临时目录的下载路径（exe 目录不可写时使用）
     *
     * @param[in]   {version} const QString& 新版本号
     * @return      系统临时目录下的下载路径；版本号不合法时返回空字符串
     * @doxygen_sig_fp 9ef7caca9a71add1
     */
    static QString get_fallback_temp_path(const QString &version);

    /**
     * @brief       桌面兜底文件路径（桌面 + 正式文件名）
     *
     * @param[in]   {version} const QString& 新版本号（如 SV01.011）
     * @return      桌面上的目标路径；版本号不合法时返回空字符串
     * @doxygen_sig_fp a2d9d2b26d880cdd
     */
    static QString get_desktop_path(const QString &version);

    /**
     * @brief       启动已下载并校验通过的新版本
     *
     * @param[in]   {newExePath} const QString& 新版本文件的绝对路径
     * @param[out]  {error} QString* 失败原因
     * @return      启动成功返回 true（成功后调用方退出当前进程）
     * @doxygen_sig_fp 82ec8eacbc4ba6e1
     */
    static bool start_new_version(const QString &newExePath, QString *error);

    /**
     * @brief       启动时清理程序目录里比当前版本旧的同系列 exe（在线更新残留）
     *
     * @return      none
     * @doxygen_sig_fp 4a5688be5d309984
     */
    static void cleanup_old_versions();

    /**
     * @brief       启动时清理旧版替换方案留下的 .old / .new 残留
     *
     * @return      none
     * @doxygen_sig_fp 8c9be3afadd32fd7
     */
    static void cleanup_leftovers();

    /**
     * @brief       把下载好的新版本另存到桌面（不可写目录兜底）
     *
     * @param[in]   {sourcePath} const QString& 已校验的新版本文件路径
     * @param[in]   {version} const QString& 新版本号
     * @param[out]  {outPath} QString* 另存后的桌面文件路径
     * @param[out]  {error} QString* 失败原因
     * @return      另存成功返回 true
     * @doxygen_sig_fp 97adfaef6518657e
     */
    static bool save_to_desktop(const QString &sourcePath, const QString &version,
                                QString *outPath, QString *error);
};
