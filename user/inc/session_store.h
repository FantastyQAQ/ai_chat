/**
 * @file        session_store.h
 * @brief       会话持久化接口与数据结构声明（Session/SessionMeta）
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

#include "llm/llm_types.h"

#include <QDateTime>
#include <QString>
#include <QVector>

/// 会话元信息（列表展示用）
struct SessionMeta {
    QString id;
    QString title;
    QDateTime createdAt;
    QDateTime updatedAt;
    int messageCount = 0;
    bool pinned = false;
};

/// 会话完整数据
struct Session {
    QString id;
    QString title;
    QDateTime createdAt;
    QDateTime updatedAt;
    bool titleLocked = false;
    bool pinned = false;
    QVector<llm::Message> messages;
};

/// 会话持久化：AppDataLocation/sessions/<id>.json，QSaveFile 原子写入
class SessionStore {
public:
    /**
     * @brief       构造会话存储对象
     *
     * @param[in]   {dataDir} const QString& 数据目录
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 9e56ec9ba3d9cbf7
     */
    explicit SessionStore(const QString &dataDir);

    /**
     * @brief       获取并创建应用数据目录
     *
     * @return      应用数据目录路径
     * @doxygen_sig_fp dc1a4e987bb64263
     */
    QString data_dir() const { return m_data_dir; }
    /**
     * @brief       获取并创建会话存储目录
     *
     * @return      字符串结果
     * @doxygen_sig_fp f0183ed4981ce514
     */
    QString sessions_dir() const;

    /**
     * @brief       创建并保存一个新会话
     *
     * @return      会话对象
     * @doxygen_sig_fp dd055d12f8170e42
     */
    Session create_session() const;
    /**
     * @brief       列出全部会话摘要并按时间排序
     *
     * @return      会话摘要列表
     * @doxygen_sig_fp f59d95a0e6446bf2
     */
    QVector<SessionMeta> list_sessions() const;
    /**
     * @brief       读取指定会话 JSON 文件
     *
     * @param[in]   {id} const QString& 对象标识
     * @param[out]  {out} Session* 输出结果
     * @param[out]  {error} QString* 错误信息输出
     * @return      操作是否成功
     * @doxygen_sig_fp dae160106cb7a31f
     */
    bool load_session(const QString &id, Session *out, QString *error = nullptr) const;
    /**
     * @brief       原子保存会话 JSON 文件
     *
     * @param[in]   {session} const Session& 会话对象
     * @param[out]  {error} QString* 错误信息输出
     * @return      操作是否成功
     * @doxygen_sig_fp fdf4281c507496ad
     */
    bool save_session(const Session &session, QString *error = nullptr) const;
    /**
     * @brief       将指定会话原子写入给定目录（用于导入暂存区）
     *
     * @param[in]   {dir} const QString& 目标目录
     * @param[in]   {session} const Session& 会话对象
     * @param[in]   {error} QString*= 错误信息输出
     * @return      操作是否成功
     * @doxygen_sig_fp 149b28284381942e
     */
    bool save_session_to_dir(const QString &dir, const Session &session, QString *error = nullptr) const;
    /**
     * @brief       删除指定会话及本地文件
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      操作是否成功
     * @doxygen_sig_fp f322c33ed5534732
     */
    bool delete_session(const QString &id) const;

    /**
     * @brief       生成新的实体 ID
     *
     * @return      字符串结果
     * @doxygen_sig_fp 0ae6e4233738d6f2
     */
    static QString new_id();
    /**
     * @brief       返回新会话的默认标题
     *
     * @return      字符串结果
     * @doxygen_sig_fp 8457c3688666dbaa
     */
    static QString default_title();
    /**
     * @brief       生成会话摘要预览文本
     *
     * @param[in]   {session} const Session& 会话对象
     * @return      字符串结果
     * @doxygen_sig_fp da71f826d7e31aa5
     */
    static QString make_preview(const Session &session);

    /**
     * @brief       校验会话 ID 是否可安全用作文件名
     *
     * @param[in]   {id} const QString& 会话 ID
     * @return      安全返回 true
     * @doxygen_sig_fp db4e049694047a7c
     */
    static bool check_safe_id(const QString &id);
    /**
     * @brief       恢复中断导入遗留的孤儿备份并清理暂存目录
     *
     * @return      none
     * @doxygen_sig_fp c674a508ed0cc345
     */
    void recover_interrupted_backups() const;

private:
    /**
     * @brief       返回指定会话的 JSON 文件路径
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      字符串结果
     * @doxygen_sig_fp 4d1631ebfebb08e7
     */
    QString session_path(const QString &id) const;

    QString m_data_dir;
};
