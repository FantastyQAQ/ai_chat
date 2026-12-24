/**
 * @file        about_dialog.cpp
 * @brief       关于对话框实现：居中展示应用元信息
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
#include "about_dialog.h"

#include "app_info.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QStringList>
#include <QVBoxLayout>

/**
 * @brief       构造关于对话框并搭建居中界面
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @details     图标、标题、简介、元信息与按钮全部水平居中显示
 * @doxygen_sig_fp eb29c6acf32f318f
 */
AboutDialog::AboutDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("关于 ") + QString::fromLatin1(APP_DISPLAY_NAME));
    // 去掉对话框标题栏上的问号按钮（Windows 默认会加，观感突兀）
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setFixedWidth(420);

    QVBoxLayout *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 22);
    root->setSpacing(8);

    // 应用图标（水平居中）
    QHBoxLayout *icon_row = new QHBoxLayout();
    QLabel *icon = new QLabel(this);
    QPixmap pix(QStringLiteral(":/icon/app_256.ico"));
    if (!pix.isNull())
        icon->setPixmap(pix.scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    icon->setFixedSize(64, 64);
    icon->setAlignment(Qt::AlignCenter);
    icon_row->addStretch(1);
    icon_row->addWidget(icon);
    icon_row->addStretch(1);
    root->addLayout(icon_row);
    root->addSpacing(4);

    // 应用名与版本（大标题）
    QLabel *name = new QLabel(QString::fromLatin1(APP_FULL_TITLE), this);
    name->setAlignment(Qt::AlignCenter);
    name->setStyleSheet(QStringLiteral("font-size:17px;font-weight:600;color:#1f2328;"));
    root->addWidget(name);

    // 简介
    QLabel *desc = new QLabel(QStringLiteral("基于 Qt Widgets 的原生 AI 对话桌面应用"), this);
    desc->setAlignment(Qt::AlignCenter);
    desc->setWordWrap(true);
    desc->setStyleSheet(QStringLiteral("color:#57606a;font-size:12px;"));
    root->addWidget(desc);
    root->addSpacing(6);

    // 元信息逐行居中显示
    const QStringList info_lines = {
        QStringLiteral("版本：%1").arg(QString::fromLatin1(APP_VERSION)),
        QStringLiteral("作者：%1").arg(QString::fromLatin1(APP_AUTHOR)),
        QStringLiteral("构建日期：%1").arg(QString::fromLatin1(APP_BUILD_DATE)),
        QString::fromLatin1(APP_COPYRIGHT),
    };
    for (const QString &line : info_lines) {
        QLabel *info = new QLabel(line, this);
        info->setAlignment(Qt::AlignCenter);
        info->setWordWrap(true);
        info->setStyleSheet(QStringLiteral("color:#57606a;font-size:12px;"));
        root->addWidget(info);
    }

    QLabel *tech = new QLabel(
        QStringLiteral("Qt %1 · C++17 · Qt Widgets").arg(QString::fromLatin1(qVersion())), this);
    tech->setAlignment(Qt::AlignCenter);
    tech->setStyleSheet(QStringLiteral("color:#8c959f;font-size:11px;"));
    root->addWidget(tech);
    root->addSpacing(10);

    // 确定按钮居中
    QHBoxLayout *buttons = new QHBoxLayout();
    buttons->addStretch(1);
    QPushButton *ok = new QPushButton(QStringLiteral("确定"), this);
    ok->setDefault(true);
    ok->setMinimumWidth(120);
    ok->setMinimumHeight(34);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    buttons->addWidget(ok);
    buttons->addStretch(1);
    root->addLayout(buttons);

    resize(380, 340);
}
