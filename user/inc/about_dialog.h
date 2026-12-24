/**
 * @file        about_dialog.h
 * @brief       关于对话框声明：展示应用元信息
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

#include <QDialog>

/// 关于对话框：展示 app_info.h 元信息
class AboutDialog : public QDialog {
    Q_OBJECT
public:
    /**
     * @brief       构造关于对话框并展示应用元信息
     *
     */
    explicit AboutDialog(QWidget *parent = nullptr);
};