/**
 * @file        update_manifest.h
 * @brief       在线更新清单解析结果与版本号比较接口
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

#include <QByteArray>
#include <QString>

/**
 * @brief 在线更新清单（latest.json）解析结果
 *
 * 只承载「解析并校验通过」的数据；解析失败时通过 error 返回原因，
 * valid 保持 false，调用方据此拒绝后续流程。
 */
struct UpdateManifest
{
    int schema = 0;          ///< 清单格式版本，目前只认 1
    QString appId;           ///< 应用标识，必须等于 UPDATE_APP_ID
    QString version;         ///< 显示版本号（如 SV01.000）
    qint64 size = 0;         ///< exe 字节数
    QString sha256;          ///< exe 的 SHA256（小写十六进制）
    QString url;             ///< exe 的相对路径（相对 UPDATE_BASE_URL）
    QString publishedAt;     ///< 发布时间（仅用于展示）
    QString notes;           ///< 更新说明（纯文本，\n 换行）
    QString error;           ///< 校验失败原因（valid 为 false 时有效）

    /**
     * @brief       清单是否已通过基本校验
     *
     * @return      通过基本校验返回 true
     * @doxygen_sig_fp 0e7b8fd5f3f35cb3
     */
    bool check_valid() const { return error.isEmpty(); }
};

/**
 * @brief 解析并校验清单的原始 JSON 字节
 * @param raw 清单原始字节（必须与签名时的字节完全一致）
 * @param out 解析结果
 * @return 解析并校验通过返回 true
 * @doxygen_sig_fp c5d3681d92e98d0a
 */
bool parse_manifest(const QByteArray &raw, UpdateManifest *out);

/**
 * @brief 解析版本号（SV01.001 → 主版本 1、序号 1）
 * @param version 版本号字符串，必须严格形如 SVnn.nnn
 * @param major 输出主版本号
 * @param minor 输出序号
 * @return 格式符合返回 true
 * @doxygen_sig_fp 455d68f9b1ed12bb
 */
bool parse_version(const QString &version, int *major, int *minor);
