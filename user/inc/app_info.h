/**
 * @file        app_info.h
 * @brief       应用元信息集中定义（名称、版本、作者与默认配置，供 C++ 与资源脚本共用）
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

/// 应用元信息（集中定义，供 C++ 与 Windows 资源脚本共用）

#define APP_NAME "ai_chat"
#define APP_DISPLAY_NAME "AI Chat"
#define APP_ORIGINAL_FILENAME "ai_chat.exe"
#define APP_VERSION "SV01.000"
#define APP_VERSION_MAJOR 1
#define APP_VERSION_MINOR 0
#define APP_VERSION_PATCH 0
#define APP_AUTHOR "lch"
#define APP_COPYRIGHT "Copyright (C) 2026 lch"
#define APP_BUILD_DATE __DATE__
#define APP_FULL_TITLE APP_DISPLAY_NAME " " APP_VERSION
#define APP_ORG_NAME "lch"
#define APP_ORG_DOMAIN "lch.local"
#define APP_DEFAULT_BASE_URL "https://api.deepseek.com"
#define APP_DEFAULT_MODEL "deepseek-flash"

namespace app_info {
inline constexpr const char *name = APP_NAME;
inline constexpr const char *display_name = APP_DISPLAY_NAME;
inline constexpr const char *original_filename = APP_ORIGINAL_FILENAME;
inline constexpr const char *version = APP_VERSION;
inline constexpr const char *author = APP_AUTHOR;
inline constexpr const char *copyright_text = APP_COPYRIGHT;
inline constexpr const char *build_date = APP_BUILD_DATE;
inline constexpr const char *full_title = APP_FULL_TITLE;
inline constexpr const char *default_base_url = APP_DEFAULT_BASE_URL;
inline constexpr const char *default_model = APP_DEFAULT_MODEL;
} // namespace app_info
