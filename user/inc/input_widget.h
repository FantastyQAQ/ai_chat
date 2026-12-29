/**
 * @file        input_widget.h
 * @brief       输入区控件接口声明：多行输入、附件卡片与深度思考/联网搜索开关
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
#include "model_provider.h"

#include <QComboBox>
#include <QFrame>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>

class ChatInputEdit;
class QDragEnterEvent;
class QDropEvent;
class QHBoxLayout;
class QEvent;
class QResizeEvent;
class TokenStatsLine;
struct LiveTokenStatsSnapshot;

/// 输入区：多行输入（Enter 发送 / Shift+Enter 换行）、附件卡片行、深度思考/联网搜索开关
class InputWidget : public QWidget {
    Q_OBJECT
public:
    /**
     * @brief       构造输入区控件并搭建界面
     *
     */
    explicit InputWidget(QWidget *parent = nullptr);

    /**
     * @brief       设置输入区草稿附件列表
     *
     * @param[in]   {drafts} const QVector<llm::MessageAttachment>& 草稿附件列表
     * @return      none
     * @doxygen_sig_fp ea122dbf17a254aa
     */
    void set_drafts(const QVector<llm::MessageAttachment> &drafts);
    /**
     * @brief       获取当前草稿附件列表
     *
     * @return      当前草稿附件列表
     * @doxygen_sig_fp 20fd684f0513d1d9
     */
    QVector<llm::MessageAttachment> drafts() const { return m_drafts; }
    /**
     * @brief       清空草稿附件
     *
     * @return      none
     * @doxygen_sig_fp f05984416c629db6
     */
    void clear_drafts();
    /**
     * @brief       发送成功后清空输入区与草稿
     *
     * @return      none
     * @doxygen_sig_fp 6de1d7545b9712ba
     */
    void clear_after_send();
    /**
     * @brief       更新指定附件卡片展示
     *
     * @param[in]   {updated} const llm::MessageAttachment& 更新后的附件
     * @return      none
     * @doxygen_sig_fp 4e0f418d379602ae
     */
    void update_attachment(const llm::MessageAttachment &updated);
    /**
     * @brief       移除指定附件卡片
     *
     * @param[in]   {id} const QString& 对象标识
     * @return      none
     * @doxygen_sig_fp 982245cf7ea6574a
     */
    void remove_attachment_card(const QString &id);
    /**
     * @brief       向输入区添加附件卡片
     *
     * @param[in]   {att} const llm::MessageAttachment& 附件对象
     * @return      none
     * @doxygen_sig_fp 262fff225cdaa34a
     */
    void add_attachment(const llm::MessageAttachment &att);

    /**
     * @brief       设置发送中按钮与输入状态
     *
     * @param[in]   {sending} bool 是否正在发送
     * @return      none
     * @doxygen_sig_fp 664c70814cc062e0
     */
    void set_sending(bool sending);
    /**
     * @brief       设置深度思考开关勾选状态
     *
     * @param[in]   {checked} bool 是否勾选
     * @return      none
     * @doxygen_sig_fp 5fa2256054778d1a
     */
    void set_thinking_checked(bool checked);
    /**
     * @brief       设置联网搜索开关勾选状态
     *
     * @param[in]   {checked} bool 是否勾选
     * @return      none
     * @doxygen_sig_fp 7d1732922d706177
     */
    void set_search_checked(bool checked);
    /**
     * @brief       刷新模型选择器：列出可发送提供商的全部模型，并选中当前模型
     *
     * @param[in]   {providers} const QVector<ModelProvider>& 提供商列表
     * @param[in]   {providerId} const QString& 当前提供商 ID
     * @param[in]   {model} const QString& 当前模型 ID
     * @return      none
     * @doxygen_sig_fp 3d935b71d7ca84be
     */
    void set_model_choices(const QVector<ModelProvider> &providers, const QString &providerId,
                           const QString &model);
    /**
     * @brief       设置深度思考与联网搜索是否可用（思考仅 DeepSeek 账号支持，搜索仅 deepseek-flash 支持）
     *
     * @param[in]   {thinking_enabled} bool 深度思考是否可用
     * @param[in]   {search_enabled} bool 联网搜索是否可用
     * @return      none
     * @doxygen_sig_fp 8382f7cabfb304d6
     */
    void set_deepseek_options_enabled(bool thinking_enabled, bool search_enabled);
    /**
     * @brief       设置图片附件内联模式（非 DeepSeek 协议下无需等待上传，草稿卡片显示就绪）
     *
     * @param[in]   {inline_attachments} bool 是否启用内联附件模式
     * @return      none
     * @doxygen_sig_fp 72c8fe1a02c21d1f
     */
    void set_inline_attachments(bool inline_attachments);
    /**
     * @brief       返回深度思考开关是否勾选
     *
     * @return      判断结果
     * @doxygen_sig_fp faad40c0d368cbc1
     */
    bool thinking_checked() const;
    /**
     * @brief       返回联网搜索开关是否勾选
     *
     * @return      判断结果
     * @doxygen_sig_fp 8497b3c161d78ba3
     */
    bool search_checked() const;
    /**
     * @brief       设置输入区控件可用状态
     *
     * @param[in]   {enabled} bool 是否启用
     * @return      none
     * @doxygen_sig_fp 02811168cd403a99
     */
    void set_enabled_state(bool enabled);
    /**
     * @brief       让输入框获得焦点
     *
     * @return      none
     * @doxygen_sig_fp 337d3c5c7dbfdf72
     */
    void focus_input();

    /**
     * @brief       按消息内容列的左边界与宽度调整输入框位置
     *
     * @param[in]   {left} int 内容列左边界
     * @param[in]   {width} int 内容列宽度
     * @return      none
     * @doxygen_sig_fp 03521fdf52da643a
     */
    void set_content_layout(int left, int width);
    /**
     * @brief       刷新输入框下方的统计状态带（会话统计 / Token 用量 / 实时 Token 统计）
     *
     * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 实时统计快照
     * @return      none
     * @doxygen_sig_fp 5b6fcb0f925344ce
     */
    void set_token_stats_snapshot(const LiveTokenStatsSnapshot &snapshot);

signals:
    /**
     * @brief       信号：请求发送消息
     *
     * @param[in]   {text} const QString& 输入的消息文本
     * @param[in]   {attachments} const QVector<llm::MessageAttachment>& 随消息发送的附件列表
     * @param[in]   {thinking} bool 是否开启深度思考
     * @param[in]   {search} bool 是否开启联网搜索
     * @return      none
     * @doxygen_sig_fp 490bcbead35e2ccb
     */
    void send_requested(const QString &text, const QVector<llm::MessageAttachment> &attachments,
                        bool thinking, bool search);
    /**
     * @brief       信号：请求停止生成
     *
     * @return      none
     * @doxygen_sig_fp 20db581058e2bb9b
     */
    void stop_requested();
    /**
     * @brief       信号：请求添加文件
     *
     * @param[in]   {paths} const QStringList& 新增的文件路径列表
     * @return      none
     * @doxygen_sig_fp 5ed492fd4b214ae2
     */
    void files_added(const QStringList &paths);
    /**
     * @brief       信号：请求添加粘贴图片
     *
     * @param[in]   {image} const QImage& 粘贴的图片
     * @return      none
     * @doxygen_sig_fp 24584f7bc4c260b4
     */
    void image_pasted(const QImage &image);
    /**
     * @brief       信号：请求移除附件
     *
     * @param[in]   {id} const QString& 待移除的附件 ID
     * @return      none
     * @doxygen_sig_fp f75c62bddb7e5b93
     */
    void attachment_remove_requested(const QString &id);
    /**
     * @brief       信号：请求重试上传附件
     *
     * @param[in]   {id} const QString& 重试上传的附件 ID
     * @return      none
     * @doxygen_sig_fp e8efa6c962c42ad6
     */
    void attachment_retry_requested(const QString &id);
    /**
     * @brief       信号：深度思考开关变化
     *
     * @param[in]   {checked} bool 深度思考开关是否勾选
     * @return      none
     * @doxygen_sig_fp 1f3757be23a6b91e
     */
    void thinking_changed(bool checked);
    /**
     * @brief       信号：联网搜索开关变化
     *
     * @param[in]   {checked} bool 联网搜索开关是否勾选
     * @return      none
     * @doxygen_sig_fp e90f339855c441cd
     */
    void search_changed(bool checked);
    /**
     * @brief       信号：模型选择器切换了提供商或模型
     *
     * @param[in]   {providerId} const QString& 提供商 ID
     * @param[in]   {model} const QString& 模型 ID
     * @return      none
     * @doxygen_sig_fp 6114ea539ccc55c4
     */
    void model_changed(const QString &providerId, const QString &model);

protected:
    /**
     * @brief       处理被监视对象的事件
     *
     * @param[in]   {watched} QObject* 被监视对象
     * @param[in]   {event} QEvent* 事件对象
     * @return      操作是否成功
     * @doxygen_sig_fp d7c1ad4cf5081963
     */
    bool eventFilter(QObject *watched, QEvent *event) override;
    /**
     * @brief       处理拖拽进入事件
     *
     * @param[in]   {event} QDragEnterEvent* 事件对象
     * @return      none
     * @doxygen_sig_fp ab3be2077e3df1ac
     */
    void dragEnterEvent(QDragEnterEvent *event) override;
    /**
     * @brief       处理文件拖放事件
     *
     * @param[in]   {event} QDropEvent* 事件对象
     * @return      none
     * @doxygen_sig_fp 834c60dee2b024c1
     */
    void dropEvent(QDropEvent *event) override;

    /**
     * @brief       处理输入区窗口尺寸变化并重算外边距
     *
     * @param[in]   {event} QResizeEvent* 尺寸变化事件对象
     * @return      none
     * @doxygen_sig_fp eae49f7ec9f96b14
     */
    void resizeEvent(QResizeEvent *event) override;

private slots:
    /**
     * @brief       处理发送按钮点击
     *
     * @return      none
     * @doxygen_sig_fp 007560914a788103
     */
    void on_send_clicked();
    /**
     * @brief       处理附件按钮点击
     *
     * @return      none
     * @doxygen_sig_fp b9f0da4c5eb416f2
     */
    void on_attach_clicked();
    /**
     * @brief       处理输入文本变化
     *
     * @return      none
     * @doxygen_sig_fp 2947ba5554e355b9
     */
    void on_text_changed();

private:
    /**
     * @brief       重建附件卡片列表
     *
     * @return      none
     * @doxygen_sig_fp 749ea4a59377ddce
     */
    void rebuild_attachment_cards();
    /**
     * @brief       创建单个附件卡片控件
     *
     * @param[in]   {att} const llm::MessageAttachment& 附件对象
     * @return      创建好的控件
     * @doxygen_sig_fp c26345830445bbe9
     */
    QWidget *make_attachment_card(const llm::MessageAttachment &att);
    /**
     * @brief       判断是否存在阻塞发送的附件
     *
     * @return      判断结果
     * @doxygen_sig_fp f057c6a8c5d0a396
     */
    bool has_blocking_attachments() const;

    /**
     * @brief       更新输入框外层左右边距
     *
     * @return      none
     * @doxygen_sig_fp a397921130d34a98
     */
    void update_outer_margins();

    QHBoxLayout *m_outer_layout = nullptr;
    QFrame *m_input_frame = nullptr;
    int m_content_left = -1;     ///< 消息列左边界（-1 表示尚未同步）
    int m_content_width = 0;     ///< 消息列实际宽度
    ChatInputEdit *m_edit = nullptr;
    QScrollArea *m_attachment_scroll = nullptr;
    QWidget *m_attachment_bar = nullptr;
    QHBoxLayout *m_attachment_layout = nullptr;
    QToolButton *m_attach_button = nullptr;
    QComboBox *m_model_combo = nullptr;
    QToolButton *m_thinking_button = nullptr;
    QToolButton *m_search_button = nullptr;
    QPushButton *m_send_button = nullptr;
    TokenStatsLine *m_token_stats_line = nullptr;

    QVector<llm::MessageAttachment> m_drafts;
    bool m_sending = false;
    bool m_inline_attachments = false; // 非 DeepSeek 协议下图片附件内联发送，不等待服务端上传
    bool m_thinking_options = true;   // 当前选中模型是否支持深度思考（非 DeepSeek 协议关闭）
    bool m_search_options = true;     // 当前选中模型是否支持联网搜索（仅 deepseek-flash 开启）
};