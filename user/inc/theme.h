/**
 * @file        theme.h
 * @brief       应用主题：浅色/深色配色映射、全局调色板与动态样式适配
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
#pragma once

#include <QColor>
#include <QObject>
#include <QString>

class QApplication;

/// 主题变化通知器：运行期切换主题时通知需要重绘自绘图标或重排富文本的控件
class ThemeNotifier : public QObject {
    Q_OBJECT
public:
    explicit ThemeNotifier(QObject *parent = nullptr)
        : QObject(parent)
    {
    }
signals:
    /**
     * @brief       信号：主题模式已切换并完成基础样式适配
     *
     * @return      none
     */
    void changed();
};

/// 应用主题：读取存储的主题模式，并把浅色样式映射为深色配色
namespace Theme {

/**
 * @brief       从本机设置读取主题模式
 *
 * @return      none
 * @doxygen_sig_fp 331bc780a2d49fbd
 */
void load_from_settings();

/**
 * @brief       当前是否为深色主题
 *
 * @return      深色返回 true
 * @doxygen_sig_fp f53a02bddca019eb
 */
bool is_dark();

/**
 * @brief       运行期立即切换主题模式（调整调色板、全部控件样式并发出通知）
 *
 * @param[in]   {dark} bool 是否深色
 * @return      none
 * @doxygen_sig_fp e41d8541fe6b9fe3
 */
void set_dark(bool dark);

/**
 * @brief       获取主题变化通知器
 *
 * @return      通知器对象指针
 * @doxygen_sig_fp 4415129a3c6b535e
 */
ThemeNotifier *notifier();

/**
 * @brief       把浅色样式字符串中的色值映射为当前主题色值
 *
 * @param[in]   {light_text} const QString& 浅色 QSS / HTML / 文本
 * @return      适配当前主题后的文本
 * @doxygen_sig_fp 3a2af2ba128bef16
 */
QString adapt(const QString &light_text);

/**
 * @brief       把单个浅色色值映射为当前主题颜色
 *
 * @param[in]   {light_hex} const QString& 浅色十六进制色值
 * @return      当前主题颜色
 * @doxygen_sig_fp cf3692902ace5aa5
 */
QColor color(const QString &light_hex);

/**
 * @brief       应用主题到 QApplication（深色调色板 + 样式变化监听）
 *
 * @param[in]   {app} QApplication* 应用对象
 * @return      none
 * @doxygen_sig_fp c66afad5295f73a6
 */
void apply(QApplication *app);

/**
 * @brief       立即适配当前已创建的全部控件样式表
 *
 * @return      none
 * @doxygen_sig_fp 18f6c4e6ab759f4c
 */
void apply_to_all_widgets();

} // namespace Theme
