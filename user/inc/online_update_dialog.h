/**
 * @file        online_update_dialog.h
 * @brief       在线更新窗口声明：检查版本、下载、校验与启动新版本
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
#include <QDialog>
#include <QString>

#include <functional>

#include "update_manifest.h"

class QLabel;
class QNetworkAccessManager;
class QNetworkReply;
class QProgressBar;
class QPushButton;
class QTextEdit;
class QTimer;
class UpdateDownloader;

/// @brief 在线更新窗口：检查版本 → 下载 → 校验 → 启动新版的完整状态机
class OnlineUpdateDialog : public QDialog
{
    Q_OBJECT

public:
    /// @brief 构造窗口
    /// @param check_busy 回调：返回 true 表示当前有对话生成任务在跑，不允许切换版本
    /// @param parent 父窗口
    explicit OnlineUpdateDialog(std::function<bool()> check_busy, QWidget *parent = nullptr);
    /**
     * @brief       析构函数（子对象由 Qt 父子关系释放）
     *
     * @return      none（构造/析构函数，无返回值）
     * @doxygen_sig_fp be7e05b5b3a4ea46
     */
    ~OnlineUpdateDialog() override;

protected:
    /**
     * @brief       下载/校验/启动过程中拦截关闭，避免半途被打断
     *
     * @param[in]   {event} QCloseEvent* 关闭事件
     * @return      none
     * @doxygen_sig_fp 14552ef9f0685c39
     */
    void closeEvent(QCloseEvent *event) override;
    /**
     * @brief       Esc 等 reject 路径同样拦截（Qt 的 reject 不会触发 closeEvent）
     *
     * @return      none
     * @doxygen_sig_fp eb387a3d97a2b038
     */
    void reject() override;

private slots:
    // 按钮
    /**
     * @brief       开始检查服务器上的最新版本
     *
     * @return      none
     * @doxygen_sig_fp 50dae351daaa2df1
     */
    void on_check();
    /**
     * @brief       开始下载新版本
     *
     * @return      none
     * @doxygen_sig_fp ccccd18fee598549
     */
    void on_install();
    /**
     * @brief       取消下载或关闭窗口
     *
     * @return      none
     * @doxygen_sig_fp f97e9fa0c1f86016
     */
    void on_cancel_or_close();

    // 网络
    /**
     * @brief       清单下载完成
     *
     * @return      none
     * @doxygen_sig_fp 5bd06445ebe6a763
     */
    void on_manifest_reply_finished();
    /**
     * @brief       签名下载完成
     *
     * @return      none
     * @doxygen_sig_fp 8f8ca4d3eec64e67
     */
    void on_signature_reply_finished();

    // 下载器
    /**
     * @brief       刷新进度条与速度显示
     *
     * @param[in]   {received} qint64 已下载字节数
     * @param[in]   {total} qint64 总字节数（-1 表示未知）
     * @param[in]   {bytesPerSec} double 瞬时速度（字节/秒）
     * @return      none
     * @doxygen_sig_fp ef539a53077101e0
     */
    void on_download_progress(qint64 received, qint64 total, double bytesPerSec);
    /**
     * @brief       下载结束（成功则进入校验）
     *
     * @param[in]   {ok} bool 是否下载成功
     * @param[in]   {error} const QString& 失败原因
     * @return      none
     * @doxygen_sig_fp 252ef511990ceed3
     */
    void on_download_finished(bool ok, const QString &error);

private:
    /// @brief 状态机状态
    enum State {
        StateIdle,          ///< 打开窗口，等待检查
        StateChecking,      ///< 正在请求清单与签名
        StateUpToDate,      ///< 已是最新版本
        StateAvailable,     ///< 发现新版本，可下载
        StateDownloading,   ///< 正在下载
        StateVerifying,     ///< 正在校验哈希
        StateApplying,      ///< 正在启动新版本
        StateManualInstall, ///< 目录不可写，已另存到桌面
        StateError          ///< 出错
    };

    // UI 构建
    /**
     * @brief       搭建窗口界面
     *
     * @return      none
     * @doxygen_sig_fp f70777bae777c6a3
     */
    void setup_ui();
    /**
     * @brief       按状态刷新控件可用性与文案
     *
     * @param[in]   {state} State 目标状态
     * @return      none
     * @doxygen_sig_fp e7418427fd1d6390
     */
    void apply_state(State state);

    // 网络请求
    /**
     * @brief       发起一次带超时的 GET 请求（超时到点会 abort 该请求）
     *
     * @param[in]   {relativePath} const QString& 相对 UPDATE_BASE_URL 的路径
     * @param[in]   {timeoutTimer} QTimer* 该请求对应的超时定时器
     * @return      新建的请求对象（失败时可能为空，由调用方检查）
     * @doxygen_sig_fp d5968af2712c32ed
     */
    QNetworkReply *start_request(const QString &relativePath, QTimer *timeoutTimer);
    /**
     * @brief       清单验签通过后比较版本
     *
     * @return      none
     * @doxygen_sig_fp 7731003537caadde
     */
    void handle_manifest_verified();
    /**
     * @brief       进入校验阶段
     *
     * @return      none
     * @doxygen_sig_fp 5c9783c7b32bab89
     */
    void verify_download();
    /**
     * @brief       决定直接启动新版本还是另存到桌面
     *
     * @return      none
     * @doxygen_sig_fp 37f3182db028862c
     */
    void apply_or_save();
    /**
     * @brief       显示错误并回到可重试状态
     *
     * @param[in]   {message} const QString& 错误说明
     * @return      none
     * @doxygen_sig_fp 4c4b02b06525051e
     */
    void show_error(const QString &message);
    /**
     * @brief       释放两个网络请求与超时定时器
     *
     * @return      none
     * @doxygen_sig_fp 8105644e36194d1c
     */
    void release_replies();
    /**
     * @brief       当前是否处于下载、校验或启动阶段（不允许关闭窗口）
     *
     * @return      处于上述阶段返回 true
     * @doxygen_sig_fp 8638e0fec1a0c92b
     */
    bool check_task_running() const;

private:
    // ---- UI 成员 ----
    QLabel *m_currentLabel = nullptr;    ///< 当前版本
    QLabel *m_latestLabel = nullptr;     ///< 最新版本与发布时间
    QLabel *m_statusLabel = nullptr;     ///< 状态文案
    QTextEdit *m_notesEdit = nullptr;    ///< 更新说明
    QProgressBar *m_progress = nullptr;  ///< 下载进度
    QLabel *m_progressLabel = nullptr;   ///< 已下载量与速度
    QPushButton *m_checkBtn = nullptr;   ///< 检查更新
    QPushButton *m_installBtn = nullptr; ///< 立即更新
    QPushButton *m_cancelBtn = nullptr;  ///< 取消下载 / 关闭

    // ---- 逻辑成员 ----
    std::function<bool()> m_checkBusy;               ///< 「对话生成任务是否在跑」回调
    UpdateDownloader *m_downloader = nullptr;        ///< 下载器
    QNetworkAccessManager *m_manager = nullptr;      ///< 网络管理器
    QNetworkReply *m_manifestReply = nullptr;        ///< 清单请求
    QNetworkReply *m_signatureReply = nullptr;       ///< 签名请求
    QTimer *m_manifestTimer = nullptr;               ///< 清单请求超时
    QTimer *m_signatureTimer = nullptr;              ///< 签名请求超时

    State m_state = StateIdle;    ///< 当前状态
    UpdateManifest m_manifest;    ///< 验签并解析通过的清单
    QByteArray m_manifestRaw;     ///< 清单原始字节（验签对象）
    QString m_downloadPath;       ///< 本次下载落盘的新版本文件路径
};
