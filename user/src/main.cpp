/**
 * @file        main.cpp
 * @brief       程序入口：初始化 QApplication 并显示主窗口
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
#include "app_info.h"
#include "main_window.h"
#include "theme.h"
#include "update_applier.h"

#include <QApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QStyleFactory>

/**
 * @brief       程序入口：初始化应用并显示主窗口
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char*[] 命令行参数数组
 * @return      整数结果
 * @doxygen_sig_fp f4b9f73e14950a17
 */
int main(int argc, char *argv[])
{
    // 4K 屏常见的 125%/150%/175% 为非整数缩放：Qt 6 默认 PassThrough 会按小数倍率缩放，
    // 字形栅格化落点不在整数像素上，屏幕上文字发虚并带彩边毛刺（截图像素看似正常但实际观感差）。
    // 此处改为整数倍率策略：175% → 200%，125% → 100%，150% → 100%，按整数像素渲染保证清晰。
    // 必须在 QApplication 构造前调用，构造后再设置无效。
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::RoundPreferFloor);
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QString::fromLatin1(APP_ORG_NAME));
    QCoreApplication::setOrganizationDomain(QString::fromLatin1(APP_ORG_DOMAIN));
    QCoreApplication::setApplicationName(QString::fromLatin1(APP_NAME));
    QCoreApplication::setApplicationVersion(QString::fromLatin1(APP_VERSION));

    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setWindowIcon(QIcon(QStringLiteral(":/icon/app_256.ico")));
    Theme::load_from_settings();
    Theme::apply(&app);

    // 在建窗口之前清理上次在线更新留下的 .old / .new 残留文件
    UpdateApplier::cleanup_leftovers();

    // 清理程序目录中比当前版本旧的同系列 exe（占用时后台重试）
    UpdateApplier::cleanup_old_versions();

    MainWindow window;
    Theme::apply_to_all_widgets();
    window.show();
    return app.exec();
}