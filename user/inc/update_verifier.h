/**
 * @file        update_verifier.h
 * @brief       更新包校验接口：清单 RSA 验签与文件 SHA256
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

/// @brief 更新包校验：清单 RSA 验签（Windows BCrypt）+ 文件 SHA256
class UpdateVerifier
{
public:
    /**
     * @brief       用内置公钥校验清单签名的原始字节
     *
     * @param[in]   {data} const QByteArray& 被签名的原始字节（清单文件内容）
     * @param[in]   {signature} const QByteArray& 签名文件内容（.sig 的原始字节）
     * @return      验签通过返回 true
     * @doxygen_sig_fp e5e51e5ee35d52ad
     */
    static bool check_signature(const QByteArray &data, const QByteArray &signature);

    /**
     * @brief       分块计算文件 SHA256（小写十六进制），失败返回空串
     *
     * @param[in]   {path} const QString& 待校验文件的绝对路径
     * @return      小写十六进制 SHA256；文件打不开或读失败返回空串
     * @doxygen_sig_fp dd447b96800c9cb1
     */
    static QString get_file_sha256(const QString &path);
};
