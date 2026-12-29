/**
 * @file        theme.cpp
 * @brief       应用主题实现：浅色到深色的色值映射表与控件样式自适应
 * @author      lch
 * @version     1.0
 * @date        20261229
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261229    <td>1.0       <td>lch       <td>创建
 * </table>
 */
#include "theme.h"

#include "app_info.h"

#include <QApplication>
#include <QEvent>
#include <QHash>
#include <QPalette>
#include <QSettings>
#include <QWidget>

namespace {

const char kLightSheetProperty[] = "_theme_light_qss"; ///< 控件动态属性：保存浅色原始样式表
bool g_dark = false;          ///< 当前进程主题是否为深色
bool g_adapting = false;      ///< 防止适配样式表触发递归事件
QPalette g_light_palette;     ///< 浅色主题的应用调色板（首次 apply 时保存）
bool g_light_palette_saved = false; ///< 是否已保存浅色调色板

/**
 * @brief       浅色 GitHub 风格色值到深色 GitHub 风格的映射表
 *
 * @return      色值映射表
 * @doxygen_sig_fp b75bfc1f22435ea6
 */
const QHash<QString, QString> &color_map()
{
    static const QHash<QString, QString> map = {
        {QStringLiteral("#ffffff"), QStringLiteral("#0d1117")},
        {QStringLiteral("#f6f8fa"), QStringLiteral("#161b22")},
        {QStringLiteral("#f3f4f6"), QStringLiteral("#21262d")},
        {QStringLiteral("#f0f2f5"), QStringLiteral("#1c2128")},
        {QStringLiteral("#eef1f4"), QStringLiteral("#262c36")},
        {QStringLiteral("#eaeef2"), QStringLiteral("#30363d")},
        {QStringLiteral("#e1e4e8"), QStringLiteral("#3d444d")},
        {QStringLiteral("#d7dee8"), QStringLiteral("#3d444d")},
        {QStringLiteral("#d0d7de"), QStringLiteral("#30363d")},
        {QStringLiteral("#afb8c1"), QStringLiteral("#6e7681")},
        {QStringLiteral("#a2acb9"), QStringLiteral("#6e7681")},
        {QStringLiteral("#8c959f"), QStringLiteral("#7d8590")},
        {QStringLiteral("#7c8798"), QStringLiteral("#768390")},
        {QStringLiteral("#6e7781"), QStringLiteral("#8b949e")},
        {QStringLiteral("#57606a"), QStringLiteral("#8b949e")},
        {QStringLiteral("#536174"), QStringLiteral("#8b949e")},
        {QStringLiteral("#344256"), QStringLiteral("#8b949e")},
        {QStringLiteral("#1f2328"), QStringLiteral("#e6edf3")},
        {QStringLiteral("#24292f"), QStringLiteral("#e6edf3")},
        {QStringLiteral("#0a3069"), QStringLiteral("#a5d6ff")},
        {QStringLiteral("#033d8b"), QStringLiteral("#79c0ff")},
        {QStringLiteral("#0550ae"), QStringLiteral("#79c0ff")},
        {QStringLiteral("#0969da"), QStringLiteral("#58a6ff")},
        {QStringLiteral("#1a56a0"), QStringLiteral("#58a6ff")},
        {QStringLiteral("#2363c5"), QStringLiteral("#58a6ff")},
        {QStringLiteral("#2b6cb0"), QStringLiteral("#58a6ff")},
        {QStringLiteral("#2f73d9"), QStringLiteral("#58a6ff")},
        {QStringLiteral("#54aeff"), QStringLiteral("#58a6ff")},
        {QStringLiteral("#d0ebff"), QStringLiteral("#1f3a5f")},
        {QStringLiteral("#ddf4ff"), QStringLiteral("#173a5e")},
        {QStringLiteral("#b6e3ff"), QStringLiteral("#2f5a85")},
        {QStringLiteral("#cf222e"), QStringLiteral("#f85149")},
        {QStringLiteral("#a40e26"), QStringLiteral("#ff7b72")},
        {QStringLiteral("#d0021b"), QStringLiteral("#f85149")},
        {QStringLiteral("#ffebe9"), QStringLiteral("#3a1d20")},
        {QStringLiteral("#ff8182"), QStringLiteral("#f85149")},
        {QStringLiteral("#1a7f37"), QStringLiteral("#3fb950")},
        {QStringLiteral("#159447"), QStringLiteral("#3fb950")},
        {QStringLiteral("#9a6700"), QStringLiteral("#d29922")},
        {QStringLiteral("#d56a16"), QStringLiteral("#e3b341")},
        {QStringLiteral("#fff8e6"), QStringLiteral("#2d2414")},
        {QStringLiteral("#f0d48a"), QStringLiteral("#6b5220")},
    };
    return map;
}

/**
 * @brief       构造深色 QPalette
 *
 * @return      深色调色板
 * @doxygen_sig_fp c8c33fd22bd58be6
 */
QPalette dark_palette()
{
    QPalette pal;
    const QColor bg(QStringLiteral("#0d1117"));
    const QColor surface(QStringLiteral("#161b22"));
    const QColor hover(QStringLiteral("#21262d"));
    const QColor border(QStringLiteral("#30363d"));
    const QColor text(QStringLiteral("#e6edf3"));
    const QColor secondary(QStringLiteral("#8b949e"));
    const QColor muted(QStringLiteral("#6e7681"));
    const QColor accent(QStringLiteral("#58a6ff"));
    pal.setColor(QPalette::Window, bg);
    pal.setColor(QPalette::WindowText, text);
    pal.setColor(QPalette::Base, bg);
    pal.setColor(QPalette::AlternateBase, surface);
    pal.setColor(QPalette::ToolTipBase, surface);
    pal.setColor(QPalette::ToolTipText, text);
    pal.setColor(QPalette::Text, text);
    pal.setColor(QPalette::Button, hover);
    pal.setColor(QPalette::ButtonText, text);
    pal.setColor(QPalette::BrightText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Light, border);
    pal.setColor(QPalette::Midlight, border);
    pal.setColor(QPalette::Mid, border);
    pal.setColor(QPalette::Dark, QColor(QStringLiteral("#010409")));
    pal.setColor(QPalette::Shadow, QColor(QStringLiteral("#010409")));
    pal.setColor(QPalette::Highlight, QColor(QStringLiteral("#1f6feb")));
    pal.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    pal.setColor(QPalette::Link, accent);
    pal.setColor(QPalette::LinkVisited, accent);
    pal.setColor(QPalette::PlaceholderText, secondary);
    pal.setColor(QPalette::Disabled, QPalette::Text, muted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, muted);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, muted);
    return pal;
}

/**
 * @brief       把单个控件的浅色样式表适配为深色并保留原始样式
 *
 * @param[in]   {widget} QWidget* 目标控件
 * @return      none
 * @doxygen_sig_fp 88648172ddc2e39d
 */
void adapt_widget_to_dark(QWidget *widget)
{
    if (!widget)
        return;
    const QString current = widget->styleSheet();
    if (current.isEmpty())
        return;
    const QString original = widget->property(kLightSheetProperty).toString();
    if (!original.isEmpty() && Theme::adapt(original) == current)
        return; // 已经是该原始样式的深色适配结果
    const QString adapted = Theme::adapt(current);
    if (adapted == current)
        return; // 不含可映射的浅色值，无需保存
    g_adapting = true;
    widget->setProperty(kLightSheetProperty, current);
    widget->setStyleSheet(adapted);
    g_adapting = false;
}

/// 监听全部控件的样式表变更，深色模式下自动把浅色样式替换为深色样式
class ThemeFilter : public QObject {
public:
    /**
     * @brief       构造主题样式过滤器
     *
     * @param[in]   {parent} QObject*= QObject* 父对象
     * @return      none
     * @doxygen_sig_fp 8de811897aa14a9a
     */
    explicit ThemeFilter(QObject *parent = nullptr)
        : QObject(parent)
    {
    }

protected:
    /**
     * @brief       过滤控件样式变化事件并适配其样式表
     *
     * @param[in]   {watched} QObject* 被监听对象
     * @param[in]   {event} QEvent* 事件对象
     * @return      是否拦截事件
     * @doxygen_sig_fp d7c1ad4cf5081963
     */
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (g_adapting)
            return false;
        const QEvent::Type type = event->type();
        if (type != QEvent::StyleChange && type != QEvent::Polish && type != QEvent::Show)
            return false;
        QWidget *widget = qobject_cast<QWidget *>(watched);
        if (!widget)
            return false;
        if (g_dark) {
            adapt_widget_to_dark(widget);
        } else if (widget->property(kLightSheetProperty).isValid()) {
            // 浅色模式下代码重新设置了样式表，旧的浅色原始记录不再可靠
            widget->setProperty(kLightSheetProperty, QVariant());
        }
        return false;
    }
};

} // namespace

/**
 * @brief       从本机设置读取主题模式
 *
 * @return      none
 * @doxygen_sig_fp b76a324a4a54e4c4
 */
void Theme::load_from_settings()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QString::fromLatin1(APP_ORG_NAME),
                       QString::fromLatin1(APP_NAME));
    g_dark = settings.value(QStringLiteral("theme/dark"), false).toBool();
}

/**
 * @brief       当前是否为深色主题
 *
 * @return      深色返回 true
 * @doxygen_sig_fp 5480733e5b2d4fee
 */
bool Theme::is_dark()
{
    return g_dark;
}

/**
 * @brief       设置当前主题模式
 *
 * @param[in]   {dark} bool 是否深色
 * @return      none
 * @doxygen_sig_fp 0cc564fcb6aa658b
 */
void Theme::set_dark(bool dark)
{
    if (g_dark == dark)
        return;
    g_dark = dark;
    if (qApp) {
        if (dark)
            qApp->setPalette(dark_palette());
        else if (g_light_palette_saved)
            qApp->setPalette(g_light_palette);
        const QWidgetList widgets = qApp->allWidgets();
        for (QWidget *widget : widgets) {
            if (!widget)
                continue;
            if (dark) {
                adapt_widget_to_dark(widget);
            } else {
                const QString original = widget->property(kLightSheetProperty).toString();
                if (!original.isEmpty()) {
                    g_adapting = true;
                    widget->setProperty(kLightSheetProperty, QVariant());
                    widget->setStyleSheet(original);
                    g_adapting = false;
                }
            }
        }
    }
    notifier()->changed();
}

/**
 * @brief       获取主题变化通知器
 *
 * @return      通知器对象指针
 * @doxygen_sig_fp 9c4ba14daef57246
 */
ThemeNotifier *Theme::notifier()
{
    static ThemeNotifier instance;
    return &instance;
}

/**
 * @brief       把浅色样式字符串中的色值映射为当前主题色值
 *
 * @param[in]   {light_text} const QString& 浅色 QSS / HTML / 文本
 * @return      适配当前主题后的文本
 * @doxygen_sig_fp 01a313f81cc81a57
 */
QString Theme::adapt(const QString &light_text)
{
    if (!g_dark || light_text.isEmpty())
        return light_text;
    QString out = light_text;
    const QHash<QString, QString> &map = color_map();
    for (auto it = map.constBegin(); it != map.constEnd(); ++it)
        out.replace(it.key(), it.value(), Qt::CaseInsensitive);
    return out;
}

/**
 * @brief       把单个浅色色值映射为当前主题颜色
 *
 * @param[in]   {light_hex} const QString& 浅色十六进制色值
 * @return      当前主题颜色
 * @doxygen_sig_fp c9bb9bc70a1f55bd
 */
QColor Theme::color(const QString &light_hex)
{
    if (g_dark) {
        const QString mapped = color_map().value(light_hex.toLower());
        if (!mapped.isEmpty())
            return QColor(mapped);
    }
    return QColor(light_hex);
}

/**
 * @brief       应用主题到 QApplication（深色调色板 + 样式变化监听）
 *
 * @param[in]   {app} QApplication* 应用对象
 * @return      none
 * @doxygen_sig_fp 940e0f7a6c6ef5bc
 */
void Theme::apply(QApplication *app)
{
    if (!app)
        return;
    if (!g_light_palette_saved) {
        g_light_palette = app->palette();
        g_light_palette_saved = true;
    }
    static ThemeFilter *filter = nullptr;
    if (!filter) {
        filter = new ThemeFilter(app);
        app->installEventFilter(filter);
    }
    if (g_dark)
        app->setPalette(dark_palette());
}

/**
 * @brief       立即适配当前已创建的全部控件样式表
 *
 * @return      none
 * @doxygen_sig_fp c12fefac3eee3521
 */
void Theme::apply_to_all_widgets()
{
    if (!g_dark || !qApp)
        return;
    const QWidgetList widgets = qApp->allWidgets();
    for (QWidget *widget : widgets)
        adapt_widget_to_dark(widget);
}
