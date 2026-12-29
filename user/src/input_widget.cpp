/**
 * @file        input_widget.cpp
 * @brief       输入区控件实现：多行输入、附件卡片与开关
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
#include "input_widget.h"

#include "attachment_manager.h"
#include "message_widget.h"
#include "token_stats_line.h"

#include <QApplication>
#include <QClipboard>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QAbstractItemView>
#include <QFileDialog>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QHBoxLayout>
#include <QImage>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QKeyEvent>
#include <QLayoutItem>
#include <QMimeData>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStyle>
#include <QTextDocument>
#include <QTextEdit>
#include <QUrl>

#include <functional>

namespace {

constexpr int kInputMaxWidth = 800;  // 输入框内容最大宽度，与消息列表 kColumnMaxWidth 保持一致

/**
 * @brief       返回输入框圆角容器的样式表（聚焦时边框变为高亮蓝）
 *
 * @param[in]   {focused} bool 输入框是否处于聚焦状态
 * @return      QSS 样式字符串
 * @doxygen_sig_fp e990b90e35e7300f
 */
QString input_frame_qss(bool focused)
{
    const QString border_color = focused ? QStringLiteral("#54aeff") : QStringLiteral("#d0d7de");
    return QStringLiteral("QFrame#inputFrame{background:#ffffff;border:1px solid %1;border-radius:14px;}")
        .arg(border_color);
}

} // namespace

/// 自定义输入框：Enter 发送、Shift+Enter 换行、输入法组词时不发送、粘贴图片
class ChatInputEdit : public QTextEdit {
public:
    /**
     * @brief       构造自定义输入编辑框
     *
     * @param[in]   {parent} QWidget*= 父对象
     * @return      结果
     * @doxygen_sig_fp c3013375c20ce5b1
     */
    explicit ChatInputEdit(QWidget *parent = nullptr)
        : QTextEdit(parent)
    {
        setAcceptRichText(false);
        setAcceptDrops(false);
        setPlaceholderText(QStringLiteral("输入消息，Enter 发送，Shift+Enter 换行"));
        setFrameShape(QFrame::NoFrame);
        document()->setDocumentMargin(2);
        setStyleSheet(QStringLiteral(
            "QTextEdit{background:transparent;border:none;color:#1f2328;font-size:14px;padding:2px 4px;}"));
    }

    std::function<void()> on_submit;
    std::function<void(const QImage &)> on_image_pasted;

protected:
    /**
     * @brief       处理按键事件（Enter 发送 / Shift+Enter 换行）
     *
     * @param[in]   {event} QKeyEvent* 事件对象
     * @return      none
     * @doxygen_sig_fp c68a138443526c1f
     */
    void keyPressEvent(QKeyEvent *event) override
    {
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
            && !(event->modifiers() & Qt::ShiftModifier)) {
            // 输入法组词期间的回车由输入法处理；Windows 下 inputMethod()->isVisible() 在输入法激活时会一直为真，不能作为判断依据
            if (!m_composing) {
                if (on_submit)
                    on_submit();
                event->accept();
                return;
            }
        }
        QTextEdit::keyPressEvent(event);
    }

    /**
     * @brief       处理输入法组词事件
     *
     * @param[in]   {event} QInputMethodEvent* 事件对象
     * @return      none
     * @doxygen_sig_fp 788146900890cd78
     */
    void inputMethodEvent(QInputMethodEvent *event) override
    {
        m_composing = !event->preeditString().isEmpty();
        QTextEdit::inputMethodEvent(event);
    }

    /**
     * @brief       处理输入框失焦事件
     *
     * @param[in]   {event} QFocusEvent* 事件对象
     * @return      none
     * @doxygen_sig_fp 28899962468f0591
     */
    void focusOutEvent(QFocusEvent *event) override
    {
        m_composing = false;
        QTextEdit::focusOutEvent(event);
    }

    /**
     * @brief       判断剪贴板内容能否插入
     *
     * @param[in]   {source} const QMimeData* MIME 数据源
     * @return      判断结果
     * @doxygen_sig_fp e9d6c662938f5513
     */
    bool canInsertFromMimeData(const QMimeData *source) const override
    {
        if (source && source->hasImage() && !source->hasUrls())
            return true;
        return QTextEdit::canInsertFromMimeData(source);
    }

    /**
     * @brief       从剪贴板插入文本或图片
     *
     * @param[in]   {source} const QMimeData* MIME 数据源
     * @return      none
     * @doxygen_sig_fp 3164d356b1558c36
     */
    void insertFromMimeData(const QMimeData *source) override
    {
        if (source && source->hasImage() && !source->hasUrls()) {
            const QImage image = qvariant_cast<QImage>(source->imageData());
            if (!image.isNull() && on_image_pasted) {
                on_image_pasted(image);
                return;
            }
        }
        QTextEdit::insertFromMimeData(source);
    }

private:
    bool m_composing = false;
};

/**
 * @brief       构造输入区控件
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 290d2ac6c57ae078
 */
InputWidget::InputWidget(QWidget *parent)
    : QWidget(parent)
{
    setAcceptDrops(true);
    // 输入区不使用弹性 stretch，而由 update_outer_margins 直接设置精确左右外边距，与消息内容列逐像素对齐
    m_outer_layout = new QHBoxLayout(this);
    m_outer_layout->setSpacing(0);
    m_outer_layout->setContentsMargins(24, 6, 24, 12);

    QWidget *content = new QWidget(this);
    content->setObjectName(QStringLiteral("inputContent"));
    content->setMaximumWidth(kInputMaxWidth);
    content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    QVBoxLayout *root = new QVBoxLayout(content);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    m_outer_layout->addWidget(content);
    update_outer_margins();

    // 输入框圆角容器：内部从上到下依次为附件预览行、多行输入框、底部工具与发送行
    QFrame *frame = new QFrame(content);
    m_input_frame = frame;
    frame->setObjectName(QStringLiteral("inputFrame"));
    frame->setStyleSheet(input_frame_qss(false));
    frame->installEventFilter(this);
    QVBoxLayout *fl = new QVBoxLayout(frame);
    fl->setContentsMargins(14, 10, 12, 10);
    fl->setSpacing(6);

    // 附件卡片行（位于输入框内部上方；高度 78 预留了横向滚动条空间，避免滚动条挤压卡片）
    m_attachment_scroll = new QScrollArea(frame);
    m_attachment_scroll->setWidgetResizable(true);
    m_attachment_scroll->setFrameShape(QFrame::NoFrame);
    m_attachment_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_attachment_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_attachment_scroll->setFixedHeight(78);
    m_attachment_scroll->setStyleSheet(QStringLiteral("QScrollArea{background:transparent;border:none;}"));
    m_attachment_bar = new QWidget(m_attachment_scroll);
    m_attachment_bar->setStyleSheet(QStringLiteral("background:transparent;"));
    m_attachment_layout = new QHBoxLayout(m_attachment_bar);
    m_attachment_layout->setContentsMargins(0, 0, 0, 4);
    m_attachment_layout->setSpacing(8);
    m_attachment_layout->addStretch(1);
    m_attachment_scroll->setWidget(m_attachment_bar);
    m_attachment_scroll->setVisible(false);
    fl->addWidget(m_attachment_scroll);

    m_edit = new ChatInputEdit(frame);
    m_edit->setMinimumHeight(38);
    m_edit->setFixedHeight(38);
    m_edit->on_submit = [this]() { on_send_clicked(); };
    m_edit->on_image_pasted = [this](const QImage &img) { emit image_pasted(img); };
    connect(m_edit, &QTextEdit::textChanged, this, &InputWidget::on_text_changed);
    m_edit->installEventFilter(this);
    fl->addWidget(m_edit);

    QHBoxLayout *controls = new QHBoxLayout();
    controls->setContentsMargins(0, 2, 0, 0);
    controls->setSpacing(6);

    // 工具按钮统一 28px 高、14px 圆角胶囊，与右侧发送按钮等高对齐；disabled 文字变淡便于识别不可用状态
    auto make_tool_button = [&](const QString &text) {
        QToolButton *b = new QToolButton(frame);
        b->setText(text);
        b->setCursor(Qt::PointingHandCursor);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        b->setFixedHeight(28);
        b->setStyleSheet(QStringLiteral(
            "QToolButton{border:1px solid transparent;border-radius:14px;padding:0 12px;color:#57606a;font-size:12px;background:transparent;}"
            "QToolButton:hover{background:#f3f4f6;}"
            "QToolButton:checked{background:#ddf4ff;border-color:#b6e3ff;color:#0969da;}"
            "QToolButton:checked:hover{background:#d0ebff;}"
            "QToolButton:disabled{color:#afb8c1;}"));
        return b;
    };

    m_attach_button = make_tool_button(QStringLiteral("＋ 附件"));
    connect(m_attach_button, &QToolButton::clicked, this, &InputWidget::on_attach_clicked);
    controls->addWidget(m_attach_button);

    m_model_combo = new QComboBox(frame);
    m_model_combo->setCursor(Qt::PointingHandCursor);
    m_model_combo->setMinimumWidth(175);
    m_model_combo->setMaximumWidth(245);
    m_model_combo->setFixedHeight(28);
    // 按当前内容宽度自适应（受 175~245 上下限约束），既能完整显示常见模型名，又不会因超长模型名挤扁后面的开关
    m_model_combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_model_combo->view()->setTextElideMode(Qt::ElideRight);
    m_model_combo->setStyleSheet(QStringLiteral(
        "QComboBox{border:1px solid #e1e4e8;border-radius:14px;padding:0 6px 0 12px;color:#1f2328;font-size:12px;background:#f6f8fa;}"
        "QComboBox:hover{background:#eef1f4;border-color:#d0d7de;}"
        "QComboBox:disabled{color:#afb8c1;}"
        "QComboBox::drop-down{border:none;width:20px;}"
        "QComboBox QAbstractItemView{background:#ffffff;border:1px solid #d0d7de;border-radius:6px;padding:4px;"
        "color:#1f2328;selection-background-color:#ddf4ff;selection-color:#0550ae;outline:none;}"));
    connect(m_model_combo, &QComboBox::currentIndexChanged, this, [this](int index) {
        m_model_combo->setToolTip(m_model_combo->currentText());
        const QStringList parts = m_model_combo->itemData(index).toString().split(QLatin1Char('\n'));
        if (parts.size() == 2)
            emit model_changed(parts.at(0), parts.at(1));
    });
    controls->addWidget(m_model_combo);

    m_thinking_button = make_tool_button(QStringLiteral("深度思考"));
    m_thinking_button->setCheckable(true);
    connect(m_thinking_button, &QToolButton::toggled, this, &InputWidget::thinking_changed);
    controls->addWidget(m_thinking_button);

    m_search_button = make_tool_button(QStringLiteral("联网搜索"));
    m_search_button->setCheckable(true);
    connect(m_search_button, &QToolButton::toggled, this, &InputWidget::search_changed);
    controls->addWidget(m_search_button);

    controls->addStretch(1);

    m_send_button = new QPushButton(QStringLiteral("发送"), frame);
    m_send_button->setCursor(Qt::PointingHandCursor);
    m_send_button->setFixedHeight(28);
    m_send_button->setMinimumWidth(68);
    m_send_button->setStyleSheet(QStringLiteral(
        "QPushButton{background:#0969da;color:#ffffff;border:none;border-radius:14px;padding:0 14px;font-size:13px;}"
        "QPushButton:hover{background:#0550ae;}"
        "QPushButton:disabled{background:#d0d7de;color:#ffffff;}"
        "QPushButton#stopButton{background:#cf222e;}"
        "QPushButton#stopButton:hover{background:#a40e26;}"));
    connect(m_send_button, &QPushButton::clicked, this, &InputWidget::on_send_clicked);
    controls->addWidget(m_send_button);

    fl->addLayout(controls);
    root->addWidget(frame);

    // 输入框下方实时 Token 统计状态带（对齐 dsh-live-token-stats 插件的外观与交互）
    m_token_stats_line = new TokenStatsLine(content);
    root->addWidget(m_token_stats_line);

    // 统一走一次文本变化处理，使初始高度与后续自适应公式完全一致，避免首字输入时高度跳动
    on_text_changed();
}

/**
 * @brief       设置输入区草稿附件列表
 *
 * @param[in]   {drafts} const QVector<llm::MessageAttachment>& 草稿附件列表
 * @return      none
 * @doxygen_sig_fp d55c953753b46e4f
 */
void InputWidget::set_drafts(const QVector<llm::MessageAttachment> &drafts)
{
    m_drafts = drafts;
    rebuild_attachment_cards();
    on_text_changed();
}

/**
 * @brief       清空草稿附件
 *
 * @return      none
 * @doxygen_sig_fp 561db501df64e504
 */
void InputWidget::clear_drafts()
{
    m_drafts.clear();
    rebuild_attachment_cards();
    on_text_changed();
}

/**
 * @brief       向输入区添加附件卡片
 *
 * @param[in]   {att} const llm::MessageAttachment& 附件对象
 * @return      none
 * @doxygen_sig_fp 9d843543cf3cd59c
 */
void InputWidget::add_attachment(const llm::MessageAttachment &att)
{
    for (const auto &a : m_drafts) {
        if (a.id == att.id)
            return;
    }
    m_drafts.append(att);
    rebuild_attachment_cards();
    on_text_changed();
}

/**
 * @brief       更新指定附件卡片展示
 *
 * @param[in]   {updated} const llm::MessageAttachment& 更新后的附件
 * @return      none
 * @doxygen_sig_fp 62c9d66084c41920
 */
void InputWidget::update_attachment(const llm::MessageAttachment &updated)
{
    bool found = false;
    for (auto &a : m_drafts) {
        if (a.id == updated.id) {
            a = updated;
            found = true;
            break;
        }
    }
    if (!found)
        return;
    rebuild_attachment_cards();
    on_text_changed();
}

/**
 * @brief       移除指定附件卡片
 *
 * @param[in]   {id} const QString& 对象标识
 * @return      none
 * @doxygen_sig_fp c58079e8deffa9de
 */
void InputWidget::remove_attachment_card(const QString &id)
{
    for (int i = m_drafts.size() - 1; i >= 0; --i) {
        if (m_drafts.at(i).id == id)
            m_drafts.removeAt(i);
    }
    rebuild_attachment_cards();
    on_text_changed();
}

/**
 * @brief       判断是否存在阻塞发送的附件
 *
 * @return      判断结果
 * @doxygen_sig_fp ba6aca065747fa76
 */
bool InputWidget::has_blocking_attachments() const
{
    for (const auto &a : m_drafts) {
        if (m_inline_attachments) {
            // 内联模式下无需等待服务端上传，但必须存在本地原件；非图片附件交给控制层拦截并给出提示
            if (a.localPath.trimmed().isEmpty())
                return true;
            continue;
        }
        // ready 表示附件已在本地就绪（例如从内联模式切换回来），DeepSeek 发送前会由控制层补上传
        if (a.uploadState != QLatin1String("uploaded") && a.uploadState != QLatin1String("ready"))
            return true;
    }
    return false;
}

/**
 * @brief       创建单个附件卡片控件
 *
 * @param[in]   {att} const llm::MessageAttachment& 附件对象
 * @return      创建好的控件
 * @doxygen_sig_fp 1c4938e1e0843b2d
 */
QWidget *InputWidget::make_attachment_card(const llm::MessageAttachment &att)
{
    QFrame *card = new QFrame(m_attachment_bar);
    card->setObjectName(QStringLiteral("attachmentCard"));
    card->setFixedHeight(62);
    card->setMinimumWidth(180);
    card->setMaximumWidth(260);
    card->setStyleSheet(QStringLiteral(
        "QFrame#attachmentCard{background:#f6f8fa;border:1px solid #d0d7de;border-radius:8px;}"));
    QHBoxLayout *hl = new QHBoxLayout(card);
    hl->setContentsMargins(8, 6, 6, 6);
    hl->setSpacing(8);

    QLabel *thumb = new QLabel(card);
    thumb->setFixedSize(42, 42);
    thumb->setAlignment(Qt::AlignCenter);
    thumb->setStyleSheet(QStringLiteral("background:#ffffff;border:1px solid #d0d7de;border-radius:6px;color:#57606a;font-size:11px;"));
    if (att.isImage && !att.localPath.isEmpty()) {
        QPixmap pix(att.localPath);
        if (!pix.isNull())
            thumb->setPixmap(pix.scaled(40, 40, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        else
            thumb->setText(QStringLiteral("IMG"));
    } else {
        QString ext = QFileInfo(att.name).suffix().toUpper();
        if (ext.isEmpty())
            ext = QStringLiteral("FILE");
        thumb->setText(ext.left(4));
    }
    hl->addWidget(thumb);

    QVBoxLayout *info = new QVBoxLayout();
    info->setContentsMargins(0, 0, 0, 0);
    info->setSpacing(2);
    QLabel *name = new QLabel(att.name, card);
    name->setToolTip(att.name);
    QFontMetrics fm(name->font());
    name->setText(fm.elidedText(att.name, Qt::ElideMiddle, 110));
    name->setStyleSheet(QStringLiteral("color:#1f2328;font-size:12px;"));
    info->addWidget(name);

    QString status_text;
    QString status_color = QStringLiteral("#57606a");
    if (m_inline_attachments) {
        status_text = QStringLiteral("%1 · 就绪").arg(MessageWidget::format_size(att.size));
    } else if (att.uploadState == QLatin1String("uploading") || att.uploadState == QLatin1String("pending"))
        status_text = QStringLiteral("%1 · 上传中…").arg(MessageWidget::format_size(att.size));
    else if (att.uploadState == QLatin1String("uploaded"))
        status_text = QStringLiteral("%1 · 已上传").arg(MessageWidget::format_size(att.size));
    else if (att.uploadState == QLatin1String("failed")) {
        status_text = QStringLiteral("上传失败");
        status_color = QStringLiteral("#cf222e");
    } else {
        status_text = MessageWidget::format_size(att.size);
    }
    QLabel *status = new QLabel(status_text, card);
    status->setStyleSheet(QStringLiteral("color:%1;font-size:11px;").arg(status_color));
    if (!att.uploadError.isEmpty())
        status->setToolTip(att.uploadError);
    info->addWidget(status);
    hl->addLayout(info, 1);

    if (!m_inline_attachments && att.uploadState == QLatin1String("failed")) {
        QToolButton *retry = new QToolButton(card);
        retry->setText(QStringLiteral("重试"));
        retry->setCursor(Qt::PointingHandCursor);
        retry->setStyleSheet(QStringLiteral("QToolButton{border:none;color:#0969da;font-size:11px;padding:2px;}"));
        const QString id = att.id;
        connect(retry, &QToolButton::clicked, this, [this, id]() { emit attachment_retry_requested(id); });
        hl->addWidget(retry);
    }
    QToolButton *remove = new QToolButton(card);
    remove->setText(QStringLiteral("×"));
    remove->setToolTip(QStringLiteral("移除附件"));
    remove->setCursor(Qt::PointingHandCursor);
    remove->setStyleSheet(QStringLiteral("QToolButton{border:none;color:#8c959f;font-size:15px;padding:0 2px;}"
                                         "QToolButton:hover{color:#cf222e;}"));
    const QString id = att.id;
    connect(remove, &QToolButton::clicked, this, [this, id]() { emit attachment_remove_requested(id); });
    hl->addWidget(remove, 0, Qt::AlignTop);
    return card;
}

/**
 * @brief       重建附件卡片列表
 *
 * @return      none
 * @doxygen_sig_fp 548ec4275b876326
 */
void InputWidget::rebuild_attachment_cards()
{
    while (QLayoutItem *item = m_attachment_layout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    for (const auto &att : m_drafts)
        m_attachment_layout->addWidget(make_attachment_card(att));
    m_attachment_layout->addStretch(1);
    m_attachment_scroll->setVisible(!m_drafts.isEmpty());
}

/**
 * @brief       设置发送中按钮与输入状态
 *
 * @param[in]   {sending} bool 是否正在发送
 * @return      none
 * @doxygen_sig_fp b71894b1fb583404
 */
void InputWidget::set_sending(bool sending)
{
    m_sending = sending;
    if (sending) {
        m_send_button->setText(QStringLiteral("停止"));
        m_send_button->setObjectName(QStringLiteral("stopButton"));
        m_send_button->setEnabled(true);
    } else {
        m_send_button->setText(QStringLiteral("发送"));
        m_send_button->setObjectName(QString());
    }
    // 重新应用样式
    m_send_button->style()->unpolish(m_send_button);
    m_send_button->style()->polish(m_send_button);
    m_send_button->update();
    m_edit->setEnabled(!sending);
    m_attach_button->setEnabled(!sending);
    // 开关可用态同时取决于当前模型能力与是否正在发送
    m_thinking_button->setEnabled(m_thinking_options && !sending);
    m_search_button->setEnabled(m_search_options && !sending);
    on_text_changed();
}

/**
 * @brief       设置深度思考开关勾选状态
 *
 * @param[in]   {checked} bool 是否勾选
 * @return      none
 * @doxygen_sig_fp 8e40ba4c6d773e43
 */
void InputWidget::set_thinking_checked(bool checked)
{
    QSignalBlocker blocker(m_thinking_button);
    m_thinking_button->setChecked(checked);
}

/**
 * @brief       刷新模型选择器：列出可发送提供商的全部模型，并选中当前模型
 *
 * @param[in]   {providers} const QVector<ModelProvider>& 提供商列表
 * @param[in]   {providerId} const QString& 当前提供商 ID
 * @param[in]   {model} const QString& 当前模型 ID
 * @return      none
 * @doxygen_sig_fp 462a3c356f3b076c
 */
void InputWidget::set_model_choices(const QVector<ModelProvider> &providers, const QString &providerId,
                                    const QString &model)
{
    bool fallback_to_first = false;
    {
        QSignalBlocker blocker(m_model_combo);
        m_model_combo->clear();
        int current = -1;
        for (const ModelProvider &p : providers) {
            if (!protocol::is_sendable(p.protocol))
                continue;
            for (const QString &m : p.models) {
                // 用换行分隔提供商与模型，避免 ID 中的符号引起歧义
                const QString data = p.id + QLatin1Char('\n') + m;
                m_model_combo->addItem(p.name + QStringLiteral(" · ") + m, data);
                if (p.id == providerId && m == model)
                    current = m_model_combo->count() - 1;
            }
        }
        if (m_model_combo->count() == 0) {
            m_model_combo->addItem(QStringLiteral("未配置模型"));
            m_model_combo->setEnabled(false);
            m_model_combo->setToolTip(QStringLiteral("请先在「设置 → 模型」中添加可用模型"));
            return;
        }
        m_model_combo->setEnabled(true);
        m_model_combo->setCurrentIndex(current >= 0 ? current : 0);
        m_model_combo->setToolTip(m_model_combo->currentText());
        fallback_to_first = (current < 0);
    }

    // 当前设置模型不可发送（如协议被过滤或已被移除）时，界面落到了第 0 项；
    // 走出信号屏蔽区后发出与用户手动切换相同的 model_changed，让 MainWindow 回写设置并刷新开关与横幅
    if (fallback_to_first && m_model_combo->count() > 0) {
        const QStringList parts = m_model_combo->itemData(0).toString().split(QLatin1Char('\n'));
        if (parts.size() == 2)
            emit model_changed(parts.at(0), parts.at(1));
    }
}

/**
 * @brief       设置深度思考与联网搜索是否可用（思考仅 DeepSeek 账号支持，搜索仅 deepseek-flash 支持）
 *
 * @param[in]   {thinking_enabled} bool 深度思考是否可用
 * @param[in]   {search_enabled} bool 联网搜索是否可用
 * @return      none
 * @doxygen_sig_fp 1992dddc5c0908f5
 */
void InputWidget::set_deepseek_options_enabled(bool thinking_enabled, bool search_enabled)
{
    m_thinking_options = thinking_enabled;
    m_search_options = search_enabled;
    m_thinking_button->setEnabled(thinking_enabled && !m_sending);
    m_thinking_button->setToolTip(thinking_enabled ? QString() : QStringLiteral("仅 DeepSeek 账号支持该选项"));
    m_search_button->setEnabled(search_enabled && !m_sending);
    QString search_hint;
    if (!search_enabled)
        search_hint = thinking_enabled ? QStringLiteral("仅 deepseek-flash 支持联网搜索")
                                       : QStringLiteral("仅 DeepSeek 账号支持该选项");
    m_search_button->setToolTip(search_hint);
}

/**
 * @brief       设置图片附件内联模式（非 DeepSeek 协议下无需等待上传，草稿卡片显示就绪）
 *
 * @param[in]   {inline_attachments} bool 是否启用内联附件模式
 * @return      none
 * @doxygen_sig_fp de64de07b834e346
 */
void InputWidget::set_inline_attachments(bool inline_attachments)
{
    if (m_inline_attachments == inline_attachments)
        return;
    m_inline_attachments = inline_attachments;
    rebuild_attachment_cards();
    on_text_changed();
}

/**
 * @brief       设置联网搜索开关勾选状态
 *
 * @param[in]   {checked} bool 是否勾选
 * @return      none
 * @doxygen_sig_fp 0c32b1cf96bbe469
 */
void InputWidget::set_search_checked(bool checked)
{
    QSignalBlocker blocker(m_search_button);
    m_search_button->setChecked(checked);
}

/**
 * @brief       返回深度思考开关是否勾选
 *
 * @return      判断结果
 * @doxygen_sig_fp 4324920f301c6772
 */
bool InputWidget::thinking_checked() const
{
    return m_thinking_button->isChecked();
}

/**
 * @brief       返回联网搜索开关是否勾选
 *
 * @return      判断结果
 * @doxygen_sig_fp 3a8c34ab1938efce
 */
bool InputWidget::search_checked() const
{
    return m_search_button->isChecked();
}

/**
 * @brief       设置输入区控件可用状态
 *
 * @param[in]   {enabled} bool 是否启用
 * @return      none
 * @doxygen_sig_fp 05374fa22d51b0fb
 */
void InputWidget::set_enabled_state(bool enabled)
{
    m_edit->setEnabled(enabled && !m_sending);
}

/**
 * @brief       让输入框获得焦点
 *
 * @return      none
 * @doxygen_sig_fp e97e963ab0d9b5ac
 */
void InputWidget::focus_input()
{
    m_edit->setFocus();
}

/**
 * @brief       发送成功后清空输入区与草稿
 *
 * @return      none
 * @doxygen_sig_fp a54d1f8dd21ff7c5
 */
void InputWidget::clear_after_send()
{
    m_edit->clear();
    clear_drafts();
}

/**
 * @brief       处理发送按钮点击
 *
 * @return      none
 * @doxygen_sig_fp bf61aef40a88a5c3
 */
void InputWidget::on_send_clicked()
{
    if (m_sending) {
        emit stop_requested();
        return;
    }
    const QString text = m_edit->toPlainText();
    if (has_blocking_attachments())
        return;
    if (text.trimmed().isEmpty() && m_drafts.isEmpty())
        return;
    const QVector<llm::MessageAttachment> atts = m_drafts;
    const bool thinking = m_thinking_button->isChecked();
    const bool search = m_search_button->isChecked();
    emit send_requested(text, atts, thinking, search);
}

/**
 * @brief       处理输入文本变化
 *
 * @return      none
 * @doxygen_sig_fp c353ef4e47b9c003
 */
void InputWidget::on_text_changed()
{
    if (m_sending) {
        m_send_button->setEnabled(true);
        return;
    }
    const QString text = m_edit->toPlainText();
    const bool has_content = !text.trimmed().isEmpty() || !m_drafts.isEmpty();
    const bool ok = has_content && !has_blocking_attachments();
    m_send_button->setEnabled(ok);
    if (m_edit) {
        // documentMargin(2) 上下共 4px + 余量 8px，单行高度稳定在 38px，与初始高度一致不跳动
        const int h = qBound(38, static_cast<int>(m_edit->document()->size().height()) + 12, 160);
        if (m_edit->height() != h)
            m_edit->setFixedHeight(h);
    }
}

/**
 * @brief       按消息内容列的左边界与宽度调整输入框位置
 *
 * @param[in]   {left} int 内容列左边界（相对聊天列）
 * @param[in]   {width} int 内容列实际宽度
 * @return      none
 * @doxygen_sig_fp 6198eec8bf88edff
 */
void InputWidget::set_content_layout(int left, int width)
{
    m_content_left = left;
    m_content_width = width;
    update_outer_margins();
}

/**
 * @brief       刷新输入框下方的统计状态带（会话统计 / Token 用量 / 实时 Token 统计）
 *
 * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 实时统计快照
 * @return      none
 * @doxygen_sig_fp 46d1e68ae874c766
 */
void InputWidget::set_token_stats_snapshot(const LiveTokenStatsSnapshot &snapshot)
{
    if (m_token_stats_line)
        m_token_stats_line->set_snapshot(snapshot);
}

/**
 * @brief       更新输入框外层左右边距
 *
 * @return      none
 * @doxygen_sig_fp a57842a3f415fc67
 */
void InputWidget::update_outer_margins()
{
    int left = 24;
    int right = 24;
    if (m_content_left >= 0 && m_content_width > 0) {
        // 同步模式：左外边距固定为 m_column->x()；右外边距补齐剩余宽度，
        // 保证 m_outer_layout 内的可用宽度严格等于 m_content_width，与消息列逐像素对齐
        left = m_content_left;
        right = qMax(0, this->width() - left - m_content_width);
    } else {
        // 首帧尚未收到同步信号时，按与消息列表相同的外边距规则估算，避免初始位置跳变
        const int vw = this->width();
        if (vw - kInputMaxWidth >= 80) {
            left = (vw - kInputMaxWidth) / 2;
            right = vw - left - kInputMaxWidth;
        } else {
            left = 20;
            right = 40;
        }
    }
    m_outer_layout->setContentsMargins(left, 6, right, 12);
}

/**
 * @brief       窗口尺寸变化时重算输入框外边距
 *
 * @param[in]   {event} QResizeEvent* 事件对象
 * @return      none
 * @doxygen_sig_fp ab08cdecee0f784f
 */
void InputWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    update_outer_margins();
}

/**
 * @brief       处理附件按钮点击
 *
 * @return      none
 * @doxygen_sig_fp aaf9fb66717364f8
 */
void InputWidget::on_attach_clicked()
{
    QStringList patterns;
    for (const QString &ext : AttachmentManager::accepted_extensions())
        patterns << QStringLiteral("*.") + ext;
    const QString filter = QStringLiteral("支持的文件 (%1);;所有文件 (*)").arg(patterns.join(QLatin1Char(' ')));
    const QStringList files = QFileDialog::getOpenFileNames(this, QStringLiteral("选择附件"), QString(), filter);
    if (!files.isEmpty())
        emit files_added(files);
}

/**
 * @brief       处理被监视对象的事件
 *
 * @param[in]   {watched} QObject* 被监视对象
 * @param[in]   {event} QEvent* 事件对象
 * @return      操作是否成功
 * @doxygen_sig_fp 1b2684064600f4a3
 */
bool InputWidget::eventFilter(QObject *watched, QEvent *event)
{
    // 点击圆角框内部空白处（非按钮、非输入文字区）时把光标交给输入框
    if (watched == m_input_frame && event->type() == QEvent::MouseButtonPress) {
        m_edit->setFocus();
        return false;
    }
    // 输入框聚焦状态切换时更新外框高亮色
    if (watched == m_edit && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)) {
        if (m_input_frame)
            m_input_frame->setStyleSheet(input_frame_qss(event->type() == QEvent::FocusIn));
    }
    return QWidget::eventFilter(watched, event);
}

/**
 * @brief       处理拖拽进入事件
 *
 * @param[in]   {event} QDragEnterEvent* 事件对象
 * @return      none
 * @doxygen_sig_fp bc534c4f76f2d410
 */
void InputWidget::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData() && (event->mimeData()->hasUrls() || event->mimeData()->hasImage())) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

/**
 * @brief       处理文件拖放事件
 *
 * @param[in]   {event} QDropEvent* 事件对象
 * @return      none
 * @doxygen_sig_fp b46798dbe18aee3c
 */
void InputWidget::dropEvent(QDropEvent *event)
{
    const QMimeData *mime = event->mimeData();
    if (!mime) {
        QWidget::dropEvent(event);
        return;
    }
    if (mime->hasUrls()) {
        QStringList files;
        for (const QUrl &url : mime->urls()) {
            if (url.isLocalFile())
                files << url.toLocalFile();
        }
        if (!files.isEmpty()) {
            emit files_added(files);
            event->acceptProposedAction();
            return;
        }
    }
    if (mime->hasImage()) {
        const QImage img = qvariant_cast<QImage>(mime->imageData());
        if (!img.isNull()) {
            emit image_pasted(img);
            event->acceptProposedAction();
            return;
        }
    }
    QWidget::dropEvent(event);
}