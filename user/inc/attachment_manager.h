/**
 * @file        attachment_manager.h
 * @brief       附件管理器接口声明：校验、本地保存、上传队列、内联附件模式与失效重传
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

#include "app_settings.h"
#include "llm/llm_types.h"

#include <QImage>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QQueue>
#include <QStringList>
#include <functional>

/// 附件校验、本地保存、上传队列、删除与失效重传
class AttachmentManager : public QObject {
    Q_OBJECT
public:
    enum Purpose {
        PurposeNone = 0,
        PurposeRichLayout = 1,
        PurposeUserData = 2
    };

    /**
     * @brief       构造附件管理器
     *
     * @param[in]   {settings} AppSettings* 设置对象
     * @param[in]   {parent} QObject* 父对象
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp e841f0ee90250f58
     */
    explicit AttachmentManager(AppSettings *settings, QObject *parent = nullptr);
    /**
     * @brief       析构 AttachmentManager 对象
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp f7f3933803b82879
     */
    ~AttachmentManager() override;

    // ---- 静态规则（便于单元测试） ----
    /**
     * @brief       返回允许上传的扩展名列表
     *
     * @return      字符串列表
     * @doxygen_sig_fp 1da5419f4efcffb6
     */
    static QStringList accepted_extensions();
    /**
     * @brief       判断扩展名是否在上传白名单内
     *
     * @param[in]   {fileName} const QString& 文件名
     * @return      判断结果
     * @doxygen_sig_fp 97495f615baf5a9b
     */
    static bool is_extension_allowed(const QString &fileName);
    /**
     * @brief       判断扩展名是否为图片类型
     *
     * @param[in]   {fileName} const QString& 文件名
     * @return      判断结果
     * @doxygen_sig_fp 894de1ae93536025
     */
    static bool is_image_extension(const QString &fileName);
    /**
     * @brief       根据扩展名确定上传 purpose
     *
     * @param[in]   {fileName} const QString& 文件名
     * @return      整数结果
     * @doxygen_sig_fp d09f078cba83bf92
     */
    static int purpose_for(const QString &fileName);
    /**
     * @brief       返回该文件允许的最大字节数
     *
     * @param[in]   {fileName} const QString& 文件名
     * @return      整数结果
     * @doxygen_sig_fp 75898e983f55a40b
     */
    static qint64 max_file_size(const QString &fileName);
    /**
     * @brief       返回单条消息附件数量上限
     *
     * @return      整数结果
     * @doxygen_sig_fp f7cb2116cc51c370
     */
    static int max_attachment_count();
    /**
     * @brief       根据扩展名推断 MIME 类型
     *
     * @param[in]   {fileName} const QString& 文件名
     * @return      字符串结果
     * @doxygen_sig_fp 4e205bde48690674
     */
    static QString mime_for(const QString &fileName);
    /**
     * @brief       长边超过限制时等比缩放图片
     *
     * @param[in]   {image} const QImage& 图片对象
     * @param[out]  {scaled} bool* 输出参数
     * @return      处理后的图片
     * @doxygen_sig_fp 87e3d2efc2fc634e
     */
    static QImage scale_image_if_needed(const QImage &image, bool *scaled = nullptr);
    /**
     * @brief       校验附件的格式、大小和数量
     *
     * @param[in]   {fileName} const QString& 文件名
     * @param[in]   {size} qint64 文件大小（字节）
     * @param[in]   {existingCount} int 当前已有附件数量
     * @return      字符串结果
     * @doxygen_sig_fp 10a6020167900956
     */
    static QString validate_attachment(const QString &fileName, qint64 size, int existingCount);

    // ---- 实例接口 ----
    /**
     * @brief       设置内联附件模式：开启后草稿附件不再上传 DeepSeek，直接标记为就绪等待随请求内联发送
     *
     * @param[in]   {inline_mode} bool 是否开启内联附件模式（非 DeepSeek 协议）
     * @return      none
     * @doxygen_sig_fp 424f4a710d87a122
     */
    void set_inline_mode(bool inline_mode);
    /**
     * @brief       按路径校验并添加多个附件
     *
     * @param[in]   {paths} const QStringList& 文件路径列表
     * @param[in]   {existingCount} int 当前已有附件数量
     * @param[out]  {errors} QStringList* 错误信息输出列表
     * @return      附件列表
     * @doxygen_sig_fp 226ba32cfefddd7d
     */
    QVector<llm::MessageAttachment> add_files(const QStringList &paths, int existingCount,
                                              QStringList *errors = nullptr);
    /**
     * @brief       从粘贴图片创建附件对象
     *
     * @param[in]   {image} const QImage& 图片对象
     * @param[in]   {existingCount} int 当前已有附件数量
     * @param[out]  {ok} bool* 是否成功输出
     * @param[out]  {error} QString* 错误信息输出
     * @return      附件对象
     * @doxygen_sig_fp 55bd0e584a62eca2
     */
    llm::MessageAttachment add_image(const QImage &image, int existingCount, bool *ok = nullptr,
                                     QString *error = nullptr);
    /**
     * @brief       重新上传指定附件
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp d58a1e098d585e29
     */
    void retry_upload(const QString &id);
    /**
     * @brief       移除附件并取消上传任务
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 50e6891b05b81561
     */
    void remove_attachment(const QString &id);
    /**
     * @brief       按 ID 获取附件元信息
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      附件对象
     * @doxygen_sig_fp 9bf614ee42a18dd9
     */
    llm::MessageAttachment attachment(const QString &id) const;
    /**
     * @brief       判断附件 ID 是否存在
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      判断结果
     * @doxygen_sig_fp e11541fa1eaecf38
     */
    bool has_attachment(const QString &id) const;
    /**
     * @brief       将附件加入上传队列并回调结果
     *
     * @param[in]   {att} const llm::MessageAttachment& 附件对象
     * @param[in]   {callback} std::function<void(bool, const llm::MessageAttachment&, const QString&)> 上传完成回调
     * @return      none
     * @doxygen_sig_fp 4bb56a4c14717979
     */
    void upload_attachment(
        const llm::MessageAttachment &att,
        std::function<void(bool, const llm::MessageAttachment &, const QString &)> callback = nullptr);
    /**
     * @brief       取消指定附件的上传，并以失败回调通知等待方（不会重新入队）
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp c2efe0930aec2897
     */
    void cancel_upload(const QString &id);
    /**
     * @brief       尽力请求服务端删除文件（不要求附件仍在草稿任务列表中）
     *
     * @param[in]   {serverId} const QString& 服务端文件 ID
     * @return      none
     * @doxygen_sig_fp eea0043270a513be
     */
    void remove_server_file(const QString &serverId);
    /**
     * @brief       返回本地附件根目录（数据目录下的 attachments）
     *
     * @return      本地附件根目录路径
     * @doxygen_sig_fp ae65748115380b11
     */
    QString attachments_dir() const;
    /**
     * @brief       关闭管理器并中止所有上传
     *
     * @return      none
     * @doxygen_sig_fp 03ee7427646d8314
     */
    void shutdown();

signals:
    /**
     * @brief       信号：附件已添加
     *
     * @param[in]   {att} const llm::MessageAttachment& 新增的附件对象
     * @return      none
     * @doxygen_sig_fp 89973281a93965d5
     */
    void attachment_added(const llm::MessageAttachment &att);
    /**
     * @brief       信号：附件状态已更新
     *
     * @param[in]   {att} const llm::MessageAttachment& 更新后的附件对象
     * @return      none
     * @doxygen_sig_fp 341bfcd7f91496ec
     */
    void attachment_updated(const llm::MessageAttachment &att);
    /**
     * @brief       信号：附件已移除
     *
     * @param[in]   {id} const QString& 被移除的附件 ID
     * @return      none
     * @doxygen_sig_fp 7fe1c2a4877dac24
     */
    void attachment_removed(const QString &id);

private:
    struct Job {
        llm::MessageAttachment att;
        bool draft = false;
        bool cancelled = false;
        std::function<void(bool, const llm::MessageAttachment &, const QString &)> callback;
        QPointer<QNetworkReply> reply;
    };

    /**
     * @brief       将附件加入上传队列
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 5a3dc3dde63985f4
     */
    void enqueue(const QString &id);
    /**
     * @brief       启动队列中下一个上传任务
     *
     * @return      none
     * @doxygen_sig_fp 35cc77caae2e21df
     */
    void start_next();
    /**
     * @brief       发起单个附件的上传请求
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 2ad5d0b5275d0f16
     */
    void start_upload(const QString &id);
    /**
     * @brief       处理文件上传响应并更新附件状态
     *
     * @param[in]   {id} const QString& 对象标识
     * @param[in]   {reply} QNetworkReply* 网络回复对象
     * @return      none
     * @doxygen_sig_fp 781005951adade4d
     */
    void on_upload_reply(const QString &id, QNetworkReply *reply);
    /**
     * @brief       请求服务端删除不再使用的文件
     *
     * @param[in]   {serverId} const QString& 服务端文件 ID
     * @return      none
     * @doxygen_sig_fp a1fa95d6c5ca19a7
     */
    void send_delete(const QString &serverId);
    /**
     * @brief       将图片保存到本地附件目录
     *
     * @param[in]   {id} const QString& 对象标识
     * @param[in]   {originalName} const QString& 原始文件名
     * @param[in]   {image} const QImage& 图片对象
     * @return      字符串结果
     * @doxygen_sig_fp e1ffbe8b20289921
     */
    QString persist_image(const QString &id, const QString &originalName, const QImage &image);
    /**
     * @brief       将文件名转换为安全的本地文件名
     *
     * @param[in]   {name} const QString& 名称
     * @return      字符串结果
     * @doxygen_sig_fp dae16d5acddedf3b
     */
    static QString safe_file_name(const QString &name);

    AppSettings *m_settings = nullptr;
    QNetworkAccessManager *m_nam = nullptr;
    QMap<QString, Job> m_jobs;
    QQueue<QString> m_queue;
    int m_active = 0;
    bool m_shutdown = false;
    bool m_inline_mode = false; ///< 非 DeepSeek 协议下草稿附件无需上传，添加后直接就绪
};