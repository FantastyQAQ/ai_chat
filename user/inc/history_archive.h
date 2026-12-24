/**
 * @file        history_archive.h
 * @brief       历史会话 ZIP 导入导出接口声明（与 DeepSeek 导出的 export_format_version 3 格式兼容）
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

#include <QString>

class SessionStore;

/// 历史会话 ZIP 导入导出：导出全部会话与本地图片原件，导入时校验后整体替换本地数据
class HistoryArchive {
public:
    /**
     * @brief       将全部会话及本地图片原件导出为 ZIP 文件
     *
     * @param[in]   {store} const SessionStore& 会话存储
     * @param[in]   {zipPath} const QString& 目标 ZIP 路径，已存在时覆盖
     * @param[out]  {error} QString* 错误信息输出
     * @return      操作是否成功
     * @doxygen_sig_fp d2b4224a5df070f1
     */
    static bool export_to_file(const SessionStore &store, const QString &zipPath, QString *error = nullptr);

    /**
     * @brief       校验 ZIP 内容后用其中的会话与图片替换全部本地数据，失败时保留原有数据
     *
     * @param[in]   {store} const SessionStore& 会话存储
     * @param[in]   {attachmentsDir} const QString& 附件目录
     * @param[in]   {zipPath} const QString& 源 ZIP 路径
     * @param[out]  {count} int* 导入的会话数量输出
     * @param[out]  {error} QString* 错误信息输出
     * @return      操作是否成功
     * @doxygen_sig_fp 5024933fa0889b67
     */
    static bool import_from_file(const SessionStore &store, const QString &attachmentsDir,
                                 const QString &zipPath, int *count = nullptr,
                                 QString *error = nullptr);
};
