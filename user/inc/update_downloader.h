/**
 * @file        update_downloader.h
 * @brief       更新包下载器声明：进度、速度与停滞超时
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

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QUrl>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QTimer;

/// @brief 更新包下载：进度/速度信号 + 停滞超时 + 可取消（同一时间只允许一个任务）
class UpdateDownloader : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief       构造更新包下载器并初始化网络管理器与定时器
     *
     */
    explicit UpdateDownloader(QObject *parent = nullptr);
    /**
     * @brief       析构时中止进行中的下载并清理未完成的临时文件
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp 0f5c9751ea407f99
     */
    ~UpdateDownloader() override;

    /**
     * @brief       开始下载到指定路径；成功与否由 download_finished 通知
     *
     * @param[in]   {url} const QUrl& 下载地址
     * @param[in]   {targetPath} const QString& 落盘的临时文件绝对路径
     * @param[in]   {expectedSize} qint64 清单声明的大小，仅用于进度显示
     * @return      none
     * @doxygen_sig_fp 03f4858283df94c8
     */
    void start(const QUrl &url, const QString &targetPath, qint64 expectedSize);

    /**
     * @brief       取消下载并删除未完成的文件
     *
     * @return      none
     * @doxygen_sig_fp 527f5f2bc54e303f
     */
    void cancel();

    /**
     * @brief       当前是否有下载任务在跑
     *
     * @return      存在未结束的请求返回 true
     * @doxygen_sig_fp f65b4602a2c5b6d5
     */
    bool check_active() const;

signals:
    /// @brief 进度变化（total 为 -1 表示服务器未给长度，界面应切忙碌态）
    void progress_changed(qint64 received, qint64 total, double bytesPerSec);
    /**
     * @brief       下载结束（ok 为 false 时 error 说明原因，已下载的文件会被删除）
     *
     * @param[in]   {ok} bool 是否下载成功
     * @param[in]   {error} const QString& 失败原因
     * @return      none
     * @doxygen_sig_fp dd66ef387f6b0690
     */
    void download_finished(bool ok, const QString &error);

private:
    /**
     * @brief       连接 QNetworkReply 的各路信号
     *
     * @param[in]   {reply} QNetworkReply* 新建的请求对象
     * @return      none
     * @doxygen_sig_fp f6ba36823d316ffc
     */
    void attach_reply(QNetworkReply *reply);
    /**
     * @brief       收尾：关闭文件、清理定时器、删除半成品（removeFile 为 true 时）
     *
     * @param[in]   {ok} bool 是否成功
     * @param[in]   {error} const QString& 失败原因
     * @param[in]   {removeFile} bool 是否删除目标文件（失败与取消时为 true）
     * @return      none
     * @doxygen_sig_fp 299112f235670773
     */
    void finish(bool ok, const QString &error, bool removeFile);
    /**
     * @brief       收到数据后重置停滞定时器
     *
     * @return      none
     * @doxygen_sig_fp 817faa29123ac8b2
     */
    void reset_stall_timer();
    /**
     * @brief       定时刷新下载速度
     *
     * @return      none
     * @doxygen_sig_fp 70ce6d269b1e30f9
     */
    void update_speed();
    /**
     * @brief       立即上报一次进度（首块数据到达时用，避免小文件看不到进度）
     *
     * @param[in]   {bytesPerSec} double 瞬时速度（字节/秒），未知时传 0
     * @return      none
     * @doxygen_sig_fp de349b19f24b7028
     */
    void report_progress(double bytesPerSec);

private:
    QNetworkAccessManager *m_manager = nullptr;  ///< 网络管理器（窗口生命周期内复用）
    QNetworkReply *m_reply = nullptr;            ///< 当前请求（同一时间只有一个）
    QFile *m_file = nullptr;                     ///< 落盘的目标文件
    QTimer *m_stallTimer = nullptr;              ///< 停滞超时定时器（每次收数据重置）
    QTimer *m_speedTimer = nullptr;              ///< 速度采样定时器（500 ms）

    QString m_targetPath;      ///< 目标文件绝对路径
    qint64 m_expectedSize = 0; ///< 清单声明的大小（用于进度与完整性校验）
    qint64 m_lastBytes = 0;    ///< 上次采样的已下载字节数
    QElapsedTimer m_lastTick;  ///< 上次采样的时刻
};
