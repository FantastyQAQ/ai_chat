/**
 * @file        models_settings_page.cpp
 * @brief       设置「模型」页实现：提供商卡片、第三方目录与自定义 API 编辑、获取可用模型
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
#include "models_settings_page.h"

#include "app_info.h"
#include "llm/deepseek_adapter.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSignalBlocker>
#include <QUrl>
#include <QUuid>

namespace {

const QString kDeepSeekId = QStringLiteral("deepseek");

/**
 * @brief       创建带标题的纵向行：标题在上，控件在下
 *
 * @param[in]   {title} const QString& 标题
 * @param[in]   {field} QWidget* 控件
 * @param[in]   {parent} QWidget* 父对象
 * @return      行控件
 * @doxygen_sig_fp 2dcf2330fcefacf0
 */
QWidget *make_labeled_row(const QString &title, QWidget *field, QWidget *parent)
{
    QWidget *row = new QWidget(parent);
    QVBoxLayout *layout = new QVBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    QLabel *label = new QLabel(title, row);
    label->setStyleSheet(QStringLiteral("font-size:13px;color:#24292f;"));
    layout->addWidget(label);
    layout->addWidget(field);
    return row;
}

/**
 * @brief       返回内置目录中指定提供商的环境变量名
 *
 * @param[in]   {id} const QString& 提供商 ID
 * @return      环境变量名，未找到时为空
 * @doxygen_sig_fp 6091c940fe1c8a35
 */
QString catalog_env_key(const QString &id)
{
    for (const ModelProvider &t : builtin_catalog()) {
        if (t.id == id)
            return t.envKey;
    }
    return QString();
}

} // namespace

/**
 * @brief       构建模型页并加载已保存的提供商
 *
 * @param[in]   {settings} AppSettings* 设置对象
 * @param[in]   {parent} QWidget* 父对象
 * @doxygen_sig_fp 58b38a6b90bebcc2
 */
ModelsSettingsPage::ModelsSettingsPage(AppSettings *settings, QWidget *parent)
    : QWidget(parent)
    , m_settings(settings)
{
    m_nam = new QNetworkAccessManager(this);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 20, 24, 20);
    root->setSpacing(12);

    QLabel *title = new QLabel(QStringLiteral("模型"), this);
    title->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;color:#1f2328;"));
    QLabel *desc = new QLabel(QStringLiteral("填入各提供商的 API 密钥即可使用其模型。"), this);
    desc->setStyleSheet(QStringLiteral("font-size:13px;color:#6e7781;"));
    root->addWidget(title);
    root->addWidget(desc);
    QLabel *warning = new QLabel(QStringLiteral("提示：API 密钥将以明文保存在本机配置文件 %1 中，请注意本机安全。")
                                     .arg(m_settings->settings_file_path()),
                                 this);
    warning->setWordWrap(true);
    warning->setStyleSheet(QStringLiteral("font-size:12px;color:#9a6700;"));
    root->addWidget(warning);

    QWidget *cards = new QWidget(this);
    m_cards_layout = new QVBoxLayout(cards);
    m_cards_layout->setContentsMargins(0, 0, 0, 0);
    m_cards_layout->setSpacing(8);
    root->addWidget(cards);

    QHBoxLayout *add_row = new QHBoxLayout();
    QPushButton *add = new QPushButton(QStringLiteral("＋ 添加提供商"), this);
    add->setCursor(Qt::PointingHandCursor);
    connect(add, &QPushButton::clicked, this, &ModelsSettingsPage::on_add_provider);
    add_row->addWidget(add);
    // DeepSeek 账号删除后提供恢复入口，避免删除后无法再使用 DeepSeek 协议专属功能
    m_restore_deepseek_button = new QPushButton(QStringLiteral("＋ 添加 DeepSeek 账号"), this);
    m_restore_deepseek_button->setCursor(Qt::PointingHandCursor);
    connect(m_restore_deepseek_button, &QPushButton::clicked, this, [this]() {
        QVector<ModelProvider> list = m_settings->providers();
        list.prepend(make_deepseek_provider(QString::fromLatin1(APP_DEFAULT_BASE_URL), QString()));
        m_settings->set_providers(list);
        reload_cards();
        emit providers_changed();
    });
    add_row->addWidget(m_restore_deepseek_button);
    add_row->addStretch(1);
    root->addLayout(add_row);

    m_editor = build_editor();
    m_editor->setVisible(false);
    root->addWidget(m_editor);
    root->addStretch(1);

    reload_cards();
}

/**
 * @brief       构建编辑器面板（页签、提供商/名称、密钥、模型列表与高级设置）
 *
 * @return      编辑器控件
 * @doxygen_sig_fp 27acebf746a40c6e
 */
QFrame *ModelsSettingsPage::build_editor()
{
    QFrame *frame = new QFrame(this);
    frame->setObjectName(QStringLiteral("editor"));
    frame->setStyleSheet(QStringLiteral("#editor{border:1px solid #d0d7de;border-radius:12px;background:#ffffff;}"));
    QVBoxLayout *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(12);

    // 页签：仅新建时可切换
    m_mode_row = new QWidget(frame);
    QHBoxLayout *tabs = new QHBoxLayout(m_mode_row);
    tabs->setContentsMargins(0, 0, 0, 0);
    tabs->setSpacing(4);
    m_mode_third = new QPushButton(QStringLiteral("第三方模型提供商"), m_mode_row);
    m_mode_custom = new QPushButton(QStringLiteral("自定义模型 API"), m_mode_row);
    QButtonGroup *group = new QButtonGroup(m_mode_row);
    for (QPushButton *b : {m_mode_third, m_mode_custom}) {
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        group->addButton(b);
        tabs->addWidget(b);
    }
    tabs->addStretch(1);
    m_mode_third->setChecked(true);
    connect(m_mode_custom, &QPushButton::toggled, this, &ModelsSettingsPage::on_mode_changed);
    layout->addWidget(m_mode_row);

    m_editor_title = new QLabel(frame);
    m_editor_title->setStyleSheet(QStringLiteral("font-size:15px;font-weight:600;color:#1f2328;"));
    m_editor_desc = new QLabel(frame);
    m_editor_desc->setWordWrap(true);
    m_editor_desc->setStyleSheet(QStringLiteral("font-size:12px;color:#6e7781;"));
    layout->addWidget(m_editor_title);
    layout->addWidget(m_editor_desc);

    // 提供商（第三方模式）
    m_catalog_combo = new QComboBox(frame);
    m_catalog_combo->addItem(QStringLiteral("请选择提供商"));
    for (const ModelProvider &t : builtin_catalog())
        m_catalog_combo->addItem(t.id);
    connect(m_catalog_combo, &QComboBox::currentIndexChanged, this, &ModelsSettingsPage::on_catalog_changed);
    m_catalog_row = make_labeled_row(QStringLiteral("提供商"), m_catalog_combo, frame);
    layout->addWidget(m_catalog_row);

    // 名称（自定义模式）
    m_name_edit = new QLineEdit(frame);
    m_name_edit->setPlaceholderText(QStringLiteral("例如 Magpie · OpenAI"));
    m_name_row = make_labeled_row(QStringLiteral("名称"), m_name_edit, frame);
    layout->addWidget(m_name_row);

    // API 密钥
    m_key_edit = new QLineEdit(frame);
    m_key_edit->setEchoMode(QLineEdit::Password);
    m_key_edit->setPlaceholderText(QStringLiteral("请输入 API 密钥"));
    m_key_hint = new QLabel(frame);
    m_key_hint->setWordWrap(true);
    m_key_hint->setStyleSheet(QStringLiteral("font-size:12px;color:#9a6700;"));
    QWidget *key_row = make_labeled_row(QStringLiteral("API 密钥"), m_key_edit, frame);
    key_row->layout()->addWidget(m_key_hint);
    layout->addWidget(key_row);

    // 模型列表
    QWidget *models = new QWidget(frame);
    QVBoxLayout *models_layout = new QVBoxLayout(models);
    models_layout->setContentsMargins(0, 0, 0, 0);
    models_layout->setSpacing(6);
    QHBoxLayout *models_head = new QHBoxLayout();
    QLabel *models_title = new QLabel(QStringLiteral("模型"), models);
    models_title->setStyleSheet(QStringLiteral("font-size:13px;color:#24292f;"));
    m_fetch_button = new QPushButton(QStringLiteral("获取可用模型"), models);
    m_fetch_button->setCursor(Qt::PointingHandCursor);
    connect(m_fetch_button, &QPushButton::clicked, this, &ModelsSettingsPage::on_fetch_models);
    models_head->addWidget(models_title);
    models_head->addStretch(1);
    models_head->addWidget(m_fetch_button);
    models_layout->addLayout(models_head);

    m_model_list = new QListWidget(models);
    m_model_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_model_list->setMaximumHeight(140);
    models_layout->addWidget(m_model_list);

    QHBoxLayout *add_row = new QHBoxLayout();
    m_model_edit = new QLineEdit(models);
    m_model_edit->setPlaceholderText(QStringLiteral("输入模型 ID，例如 gpt-4o"));
    connect(m_model_edit, &QLineEdit::returnPressed, this, &ModelsSettingsPage::on_add_model);
    QPushButton *add_model = new QPushButton(QStringLiteral("添加模型"), models);
    connect(add_model, &QPushButton::clicked, this, &ModelsSettingsPage::on_add_model);
    m_remove_button = new QPushButton(QStringLiteral("移除所选"), models);
    connect(m_remove_button, &QPushButton::clicked, this, &ModelsSettingsPage::on_remove_models);
    add_row->addWidget(m_model_edit, 1);
    add_row->addWidget(add_model);
    add_row->addWidget(m_remove_button);
    models_layout->addLayout(add_row);
    layout->addWidget(models);

    // 高级设置：API 根地址与协议
    m_advanced_toggle = new QToolButton(frame);
    m_advanced_toggle->setCheckable(true);
    m_advanced_toggle->setCursor(Qt::PointingHandCursor);
    m_advanced_toggle->setStyleSheet(QStringLiteral("QToolButton{border:none;font-size:13px;color:#24292f;}"));
    connect(m_advanced_toggle, &QToolButton::toggled, this, &ModelsSettingsPage::on_toggle_advanced);
    layout->addWidget(m_advanced_toggle, 0, Qt::AlignLeft);

    m_advanced_body = new QWidget(frame);
    QVBoxLayout *advanced_layout = new QVBoxLayout(m_advanced_body);
    advanced_layout->setContentsMargins(0, 0, 0, 0);
    advanced_layout->setSpacing(10);
    m_base_url_edit = new QLineEdit(m_advanced_body);
    m_base_url_edit->setPlaceholderText(QStringLiteral("https://api.example.com/v1"));
    advanced_layout->addWidget(make_labeled_row(QStringLiteral("API 根地址"), m_base_url_edit, m_advanced_body));
    m_protocol_combo = new QComboBox(m_advanced_body);
    for (const QString &p : protocol::selectable())
        m_protocol_combo->addItem(protocol::display_name(p), p);
    advanced_layout->addWidget(make_labeled_row(QStringLiteral("API 协议"), m_protocol_combo, m_advanced_body));
    m_advanced_body->setVisible(false);
    layout->addWidget(m_advanced_body);
    on_toggle_advanced(false);

    // 底部：状态与按钮
    m_status_label = new QLabel(frame);
    m_status_label->setWordWrap(true);
    m_status_label->setStyleSheet(QStringLiteral("font-size:12px;"));
    layout->addWidget(m_status_label);

    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->addStretch(1);
    QPushButton *cancel = new QPushButton(QStringLiteral("取消"), frame);
    connect(cancel, &QPushButton::clicked, this, &ModelsSettingsPage::on_cancel);
    m_save_button = new QPushButton(QStringLiteral("保存"), frame);
    m_save_button->setDefault(true);
    connect(m_save_button, &QPushButton::clicked, this, &ModelsSettingsPage::on_save);
    buttons->addWidget(cancel);
    buttons->addWidget(m_save_button);
    layout->addLayout(buttons);
    return frame;
}

/**
 * @brief       根据当前模式与提供商显示或隐藏编辑器中的行
 * @return      none
 * @doxygen_sig_fp a84b3e160ea5e100
 */
void ModelsSettingsPage::refresh_mode_rows()
{
    const bool deepseek = m_editing_id == kDeepSeekId;
    m_mode_row->setVisible(m_editing_id.isEmpty());
    m_catalog_row->setVisible(!deepseek && !m_custom_mode);
    m_name_row->setVisible(!deepseek && m_custom_mode);
    if (deepseek) {
        m_editor_title->setText(QStringLiteral("DeepSeek 账号"));
        m_editor_desc->setText(QStringLiteral("填入 DeepSeek 的 API 密钥即可使用其模型。"));
    } else if (m_custom_mode) {
        m_editor_title->setText(m_editing_id.isEmpty() ? QStringLiteral("添加自定义模型 API")
                                                        : QStringLiteral("编辑自定义模型 API"));
        m_editor_desc->setText(QStringLiteral("填写兼容 OpenAI 或 Anthropic 接口的 API 根地址、协议与模型即可使用。"));
    } else {
        m_editor_title->setText(m_editing_id.isEmpty() ? QStringLiteral("添加第三方模型提供商")
                                                        : QStringLiteral("编辑第三方模型提供商"));
        m_editor_desc->setText(QStringLiteral("从内置目录中选择提供商，填入其 API 密钥即可使用。"));
    }
}

/**
 * @brief       从编辑器读取提供商配置，不做校验
 *
 * @return      提供商配置
 * @doxygen_sig_fp 6a0aa015933bd762
 */
ModelProvider ModelsSettingsPage::editor_provider() const
{
    ModelProvider p;
    if (m_editing_id == kDeepSeekId) {
        p.id = kDeepSeekId;
        p.name = QStringLiteral("DeepSeek 账号");
        p.protocol = QString::fromLatin1(protocol::kDeepSeek);
    } else if (m_custom_mode) {
        p.id = m_editing_id;
        p.name = m_name_edit->text().trimmed();
        p.custom = true;
        p.protocol = m_protocol_combo->currentData().toString();
    } else {
        p.id = m_catalog_combo->currentIndex() > 0 ? m_catalog_combo->currentText() : QString();
        p.name = p.id;
        p.envKey = catalog_env_key(p.id);
        p.protocol = m_protocol_combo->currentData().toString();
    }
    if (p.id == kDeepSeekId)
        p.protocol = QString::fromLatin1(protocol::kDeepSeek);
    p.baseUrl = m_base_url_edit->text().trimmed();
    p.apiKey = m_key_edit->text().trimmed();
    for (int i = 0; i < m_model_list->count(); ++i)
        p.models.append(m_model_list->item(i)->text());
    return p;
}

/**
 * @brief       重新生成全部提供商卡片
 * @return      none
 * @doxygen_sig_fp da029bd4c11b1ee7
 */
void ModelsSettingsPage::reload_cards()
{
    while (QLayoutItem *item = m_cards_layout->takeAt(0)) {
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }
    // DeepSeek 账号缺失时显示恢复入口（默认账号仅在首次使用时自动创建，删除后不自动补回）
    bool has_deepseek = false;
    for (const ModelProvider &p : m_settings->providers()) {
        if (p.id == kDeepSeekId)
            has_deepseek = true;
        m_cards_layout->addWidget(make_card(p));
    }
    if (m_restore_deepseek_button)
        m_restore_deepseek_button->setVisible(!has_deepseek);
}

/**
 * @brief       构建一张提供商卡片
 *
 * @param[in]   {provider} const ModelProvider& 提供商配置
 * @return      卡片控件
 * @doxygen_sig_fp 2a7055718437f4fa
 */
QWidget *ModelsSettingsPage::make_card(const ModelProvider &provider)
{
    QFrame *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    card->setStyleSheet(QStringLiteral("#card{border:1px solid #d0d7de;border-radius:12px;background:#f6f8fa;}"));
    QHBoxLayout *layout = new QHBoxLayout(card);
    layout->setContentsMargins(16, 12, 16, 12);
    layout->setSpacing(8);

    QLabel *name = new QLabel(provider.name, card);
    name->setStyleSheet(QStringLiteral("font-size:14px;font-weight:600;color:#1f2328;border:none;background:transparent;"));
    layout->addWidget(name);
    if (provider.custom) {
        QLabel *tag = new QLabel(QStringLiteral("自定义"), card);
        tag->setStyleSheet(QStringLiteral("font-size:11px;color:#57606a;border:1px solid #d0d7de;border-radius:4px;padding:0 4px;background:transparent;"));
        layout->addWidget(tag);
    }

    const bool has_key = !effective_api_key(provider).isEmpty();
    const bool deepseek = provider.id == kDeepSeekId;
    QLabel *status = new QLabel(card);
    if (has_key) {
        status->setText(deepseek ? QStringLiteral("● 已登录") : QStringLiteral("● 已配置"));
        status->setStyleSheet(QStringLiteral("font-size:12px;color:#1a7f37;border:none;background:transparent;"));
    } else {
        status->setText(QStringLiteral("● 未配置"));
        status->setStyleSheet(QStringLiteral("font-size:12px;color:#8c959f;border:none;background:transparent;"));
    }
    layout->addWidget(status);
    layout->addStretch(1);

    QLabel *count = new QLabel(QStringLiteral("%1 个模型").arg(provider.models.size()), card);
    count->setStyleSheet(QStringLiteral("font-size:12px;color:#6e7781;border:none;background:transparent;"));
    layout->addWidget(count);

    const QString id = provider.id;
    QPushButton *edit = new QPushButton(QStringLiteral("编辑"), card);
    edit->setCursor(Qt::PointingHandCursor);
    connect(edit, &QPushButton::clicked, this, [this, id]() { on_edit_provider(id); });
    layout->addWidget(edit);
    QPushButton *remove = new QPushButton(QStringLiteral("删除"), card);
    remove->setCursor(Qt::PointingHandCursor);
    remove->setStyleSheet(QStringLiteral("QPushButton{color:#cf222e;}"));
    connect(remove, &QPushButton::clicked, this, [this, id]() { on_delete_provider(id); });
    layout->addWidget(remove);
    return card;
}

/**
 * @brief       打开编辑器并填入提供商配置
 *
 * @param[in]   {provider} const ModelProvider& 提供商配置，id 为空表示新建
 * @param[in]   {customMode} bool 新建时是否为自定义模式
 * @return      none
 * @doxygen_sig_fp f76e770d2a4daa3a
 */
void ModelsSettingsPage::open_editor(const ModelProvider &provider, bool customMode)
{
    m_editing = true;
    m_editing_id = provider.id;
    m_custom_mode = provider.id.isEmpty() ? customMode : provider.custom;
    const bool editing = !provider.id.isEmpty();

    {
        QSignalBlocker blocker(m_mode_third);
        QSignalBlocker blocker_custom(m_mode_custom);
        m_mode_third->setChecked(!m_custom_mode);
        m_mode_custom->setChecked(m_custom_mode);
    }
    {
        // 每次打开重建目录下拉框：新建时过滤掉已添加的内置目录项，避免重复添加覆盖已有配置；
        // 编辑时额外保留当前项自身 ID，保证 findText 能选中它
        QSignalBlocker blocker(m_catalog_combo);
        m_catalog_combo->clear();
        m_catalog_combo->addItem(QStringLiteral("请选择提供商"));
        QStringList added_ids;
        for (const ModelProvider &saved : m_settings->providers())
            added_ids.append(saved.id);
        for (const ModelProvider &t : builtin_catalog()) {
            if (t.id == provider.id || !added_ids.contains(t.id))
                m_catalog_combo->addItem(t.id);
        }
        // 编辑已有条目时保留已保存的端点，避免下拉框的选择覆盖配置
        const int index = m_catalog_combo->findText(provider.id);
        m_catalog_combo->setCurrentIndex(!m_custom_mode && editing && index > 0 ? index : 0);
        m_catalog_combo->setEnabled(!editing);
    }
    m_name_edit->setText(m_custom_mode ? provider.name : QString());
    m_key_edit->setText(provider.apiKey);
    m_key_hint->setText(provider.envKey.isEmpty() ? QString()
                                                  : QStringLiteral("未填写时使用环境变量 %1").arg(provider.envKey));
    m_model_list->clear();
    for (const QString &m : provider.models)
        add_model_item(m);
    m_model_edit->clear();

    m_base_url_edit->setText(provider.baseUrl);
    int protocol_index = m_protocol_combo->findData(provider.protocol);
    if (protocol_index < 0 && !provider.protocol.isEmpty()) {
        m_protocol_combo->addItem(protocol::display_name(provider.protocol), provider.protocol);
        protocol_index = m_protocol_combo->count() - 1;
    }
    // 新建时默认使用 OpenAI Chat Completions，兼容面最广
    const int fallback = m_protocol_combo->findData(QString::fromLatin1(protocol::kOpenAiCompletions));
    m_protocol_combo->setCurrentIndex(protocol_index >= 0 ? protocol_index : fallback);
    if (provider.id == kDeepSeekId)
        m_protocol_combo->setEnabled(false);
    else
        m_protocol_combo->setEnabled(true);

    m_advanced_toggle->setChecked(provider.id == kDeepSeekId);
    m_advanced_toggle->setText(QStringLiteral("高级设置 ›"));
    refresh_mode_rows();
    set_status(QString(), false);
    m_editor->setVisible(true);
}

/**
 * @brief       收起编辑器
 * @return      none
 * @doxygen_sig_fp 062e68113f33a160
 */
void ModelsSettingsPage::close_editor()
{
    m_editor->setVisible(false);
    m_editing = false;
    m_editing_id.clear();
    set_status(QString(), false);
}

/**
 * @brief       打开编辑器以添加新的提供商（默认第三方模式）
 * @return      none
 * @doxygen_sig_fp a7948031fbb77a9d
 */
void ModelsSettingsPage::on_add_provider()
{
    open_editor(ModelProvider(), false);
}

/**
 * @brief       打开编辑器以修改已有提供商
 *
 * @param[in]   {id} const QString& 提供商 ID
 * @return      none
 * @doxygen_sig_fp 790203782e8febbe
 */
void ModelsSettingsPage::on_edit_provider(const QString &id)
{
    const ModelProvider p = m_settings->provider(id);
    if (!p.id.isEmpty())
        open_editor(p, p.custom);
}

/**
 * @brief       删除指定提供商（含 DeepSeek 账号与第三方提供商）
 *
 * @param[in]   {id} const QString& 提供商 ID
 * @return      none
 * @doxygen_sig_fp e20191449eb60bc7
 */
void ModelsSettingsPage::on_delete_provider(const QString &id)
{
    const ModelProvider target = m_settings->provider(id);
    const auto answer = QMessageBox::question(this, QStringLiteral("删除提供商"),
                                              QStringLiteral("确定删除“%1”？").arg(target.name));
    if (answer != QMessageBox::Yes)
        return;

    QVector<ModelProvider> list = m_settings->providers();
    for (int i = list.size() - 1; i >= 0; --i) {
        if (list.at(i).id == id)
            list.remove(i);
    }
    m_settings->set_providers(list);
    if (m_settings->selected_provider_id() == id) {
        // 被删除的提供商正是当前模型：优先切到剩余第一个可发送且带模型的提供商，避免指向已删除项
        QString next_provider;
        QString next_model;
        for (const ModelProvider &p : list) {
            if (protocol::is_sendable(p.protocol) && !p.models.isEmpty()) {
                next_provider = p.id;
                next_model = p.models.first();
                break;
            }
        }
        if (next_provider.isEmpty()) {
            for (const ModelProvider &p : list) {
                if (!p.models.isEmpty()) {
                    next_provider = p.id;
                    next_model = p.models.first();
                    break;
                }
            }
        }
        m_settings->set_selected_model(next_provider, next_model);
    }
    if (m_editing_id == id)
        close_editor();
    reload_cards();
    emit providers_changed();
}

/**
 * @brief       切换「第三方模型提供商」与「自定义模型 API」页签
 *
 * @param[in]   {custom} bool 是否为自定义模式
 * @return      none
 * @doxygen_sig_fp fa6cf245c429f1f3
 */
void ModelsSettingsPage::on_mode_changed(bool custom)
{
    m_custom_mode = custom;
    refresh_mode_rows();
}

/**
 * @brief       选中内置目录中的提供商时，填入其端点、协议与环境变量提示
 *
 * @param[in]   {index} int 下拉框索引
 * @return      none
 * @doxygen_sig_fp 001094f392a53d31
 */
void ModelsSettingsPage::on_catalog_changed(int index)
{
    if (index <= 0) {
        m_base_url_edit->clear();
        m_key_hint->clear();
        return;
    }
    const QString id = m_catalog_combo->itemText(index);
    for (const ModelProvider &t : builtin_catalog()) {
        if (t.id != id)
            continue;
        m_base_url_edit->setText(t.baseUrl);
        int protocol_index = m_protocol_combo->findData(t.protocol);
        if (protocol_index < 0) {
            m_protocol_combo->addItem(protocol::display_name(t.protocol), t.protocol);
            protocol_index = m_protocol_combo->count() - 1;
        }
        m_protocol_combo->setCurrentIndex(protocol_index);
        m_key_hint->setText(t.envKey.isEmpty() ? QString()
                                               : QStringLiteral("未填写时使用环境变量 %1").arg(t.envKey));
        if (!protocol::is_sendable(t.protocol))
            set_status(QStringLiteral("该提供商使用的协议暂不支持发送，仅可配置。"), false);
        break;
    }
}

/**
 * @brief       展开或收起高级设置
 *
 * @param[in]   {checked} bool 是否展开
 * @return      none
 * @doxygen_sig_fp 949a413f15802d1c
 */
void ModelsSettingsPage::on_toggle_advanced(bool checked)
{
    m_advanced_body->setVisible(checked);
    m_advanced_toggle->setText(checked ? QStringLiteral("高级设置 ▾") : QStringLiteral("高级设置 ›"));
}

/**
 * @brief       通过提供商的 models 接口获取可用模型并加入列表
 * @return      none
 * @doxygen_sig_fp d3313eaeed620d61
 */
void ModelsSettingsPage::on_fetch_models()
{
    const ModelProvider p = editor_provider();
    const QString proto = p.protocol;
    if (proto != QLatin1String(protocol::kDeepSeek) && proto != QLatin1String(protocol::kOpenAiCompletions) &&
        proto != QLatin1String(protocol::kAnthropicMessages)) {
        set_status(QStringLiteral("该协议暂不支持获取模型列表，请手动添加模型。"), true);
        return;
    }
    const QString base = DeepSeekAdapter::normalize_base_url(p.baseUrl);
    const QUrl probe(base);
    if (!probe.isValid() || probe.host().isEmpty()) {
        set_status(QStringLiteral("请先填写有效的 API 根地址。"), true);
        return;
    }
    const QString key = effective_api_key(p);
    if (key.isEmpty()) {
        set_status(QStringLiteral("请先填写 API 密钥。"), true);
        return;
    }

    QNetworkRequest req;
    if (proto == QLatin1String(protocol::kAnthropicMessages)) {
        const QString root = base.endsWith(QLatin1String("/v1")) ? base : base + QStringLiteral("/v1");
        req = QNetworkRequest(QUrl(root + QStringLiteral("/models")));
        req.setRawHeader("x-api-key", key.toUtf8());
        req.setRawHeader("anthropic-version", "2023-06-01");
    } else {
        req = QNetworkRequest(QUrl(base + QStringLiteral("/models")));
        req.setRawHeader("Authorization", QByteArray("Bearer ") + key.toUtf8());
    }
    req.setRawHeader("accept", "application/json");
    req.setRawHeader("user-agent", QByteArray("ai_chat/") + APP_VERSION);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);

    m_fetch_button->setEnabled(false);
    set_status(QStringLiteral("正在获取模型列表…"), false);
    QNetworkReply *reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        const QString net_error = reply->errorString();
        const bool failed = reply->error() != QNetworkReply::NoError;
        reply->deleteLater();
        m_fetch_button->setEnabled(true);

        if (status == 401 || status == 403) {
            set_status(QStringLiteral("获取失败：API 密钥无效或无权访问（HTTP %1）。").arg(status), true);
            return;
        }
        if (failed || status < 200 || status >= 300) {
            set_status(QStringLiteral("获取失败：%1").arg(status > 0 ? QStringLiteral("服务端返回 HTTP %1").arg(status)
                                                                    : net_error),
                       true);
            return;
        }
        const QJsonArray data = QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
        int added = 0;
        for (const QJsonValue &v : data) {
            if (add_model_item(v.toObject().value(QStringLiteral("id")).toString().trimmed()))
                ++added;
        }
        set_status(QStringLiteral("已获取 %1 个模型，新增 %2 个。").arg(data.size()).arg(added), false);
    });
}

/**
 * @brief       将输入框中的模型 ID 加入列表
 * @return      none
 * @doxygen_sig_fp 634ef4351f7253b6
 */
void ModelsSettingsPage::on_add_model()
{
    const QString model = m_model_edit->text().trimmed();
    if (model.isEmpty())
        return;
    add_model_item(model);
    m_model_edit->clear();
}

/**
 * @brief       移除列表中选中的模型
 * @return      none
 * @doxygen_sig_fp f30e8abeea113ded
 */
void ModelsSettingsPage::on_remove_models()
{
    qDeleteAll(m_model_list->selectedItems());
}

/**
 * @brief       校验编辑内容并保存
 * @return      none
 * @doxygen_sig_fp 032a48786b84c3c6
 */
void ModelsSettingsPage::on_save()
{
    ModelProvider p;
    QString error;
    if (!collect_editor(&p, &error)) {
        set_status(error, true);
        return;
    }

    QVector<ModelProvider> list = m_settings->providers();
    bool replaced = false;
    for (ModelProvider &old : list) {
        if (old.id == p.id) {
            old = p;
            replaced = true;
        }
    }
    if (!replaced)
        list.append(p);
    m_settings->set_providers(list);

    // 当前选中的提供商若已移除该模型，回落到它的第一个模型
    const QString selected = m_settings->selected_provider_id();
    if (selected == p.id && !p.models.contains(m_settings->selected_model()))
        m_settings->set_selected_model(p.id, p.models.first());

    close_editor();
    reload_cards();
    emit providers_changed();
}

/**
 * @brief       放弃编辑并收起编辑器
 * @return      none
 * @doxygen_sig_fp 0789d9338fe7cc75
 */
void ModelsSettingsPage::on_cancel()
{
    close_editor();
}

/**
 * @brief       从编辑器读取并校验提供商配置
 *
 * @param[out]  {out} ModelProvider* 配置输出
 * @param[out]  {error} QString* 错误信息输出
 * @return      校验是否通过
 * @doxygen_sig_fp 312a0d147f20a2c1
 */
bool ModelsSettingsPage::collect_editor(ModelProvider *out, QString *error) const
{
    ModelProvider p = editor_provider();
    if (m_custom_mode) {
        if (p.name.isEmpty()) {
            *error = QStringLiteral("请填写提供商名称。");
            return false;
        }
        // 新建的自定义提供商在保存时分配唯一 ID
        if (p.id.isEmpty())
            p.id = QStringLiteral("custom-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    } else if (p.id.isEmpty()) {
        *error = QStringLiteral("请选择提供商。");
        return false;
    }
    if (p.baseUrl.isEmpty()) {
        *error = QStringLiteral("请填写 API 根地址（可在高级设置中修改）。");
        return false;
    }
    const QUrl url(p.baseUrl);
    if (!url.isValid() || (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https")) ||
        url.host().isEmpty()) {
        *error = QStringLiteral("API 根地址必须以 http:// 或 https:// 开头。");
        return false;
    }
    if (p.models.isEmpty()) {
        *error = QStringLiteral("请至少获取或添加一个模型。");
        return false;
    }
    // 防冲突保护：只有正在编辑该项（m_editing_id 等于该项 ID）才允许替换，
    // 新建模式下若 ID 已存在则拒绝保存，防止用空 API Key 静默覆盖已有配置
    for (const ModelProvider &old : m_settings->providers()) {
        if (old.id == p.id && m_editing_id != p.id) {
            *error = QStringLiteral("该提供商已添加，请直接编辑已有配置。");
            return false;
        }
    }
    *out = p;
    return true;
}

/**
 * @brief       向模型列表追加一项（已存在时忽略）
 *
 * @param[in]   {model} const QString& 模型 ID
 * @return      是否新增
 * @doxygen_sig_fp b81bd97bfc7dfa5c
 */
bool ModelsSettingsPage::add_model_item(const QString &model)
{
    if (model.isEmpty())
        return false;
    for (int i = 0; i < m_model_list->count(); ++i) {
        if (m_model_list->item(i)->text() == model)
            return false;
    }
    m_model_list->addItem(model);
    return true;
}

/**
 * @brief       显示编辑器底部的状态提示
 *
 * @param[in]   {text} const QString& 文本内容
 * @param[in]   {error} bool 是否为错误
 * @return      none
 * @doxygen_sig_fp 40b9a611c7dee3da
 */
void ModelsSettingsPage::set_status(const QString &text, bool error)
{
    m_status_label->setStyleSheet(QStringLiteral("font-size:12px;color:%1;")
                                      .arg(error ? QStringLiteral("#cf222e") : QStringLiteral("#1a7f37")));
    m_status_label->setText(text);
}
