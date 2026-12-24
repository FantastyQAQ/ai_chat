/**
 * @file        update_config.h
 * @brief       在线更新集中配置（应用标识、更新源基址与网络超时）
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

/*
 * 在线更新的集中配置（只放可调参数，具体逻辑见 update_* 系列文件）。
 * ------------------------------------------------------------------
 * 说明：
 *   UPDATE_BASE_URL 里的 IP 与端口一旦发布就不能再改：已分发的老版本
 *   客户端内置的就是这个地址，改了等于让老版本无法获取更新。
 */

// 应用标识：清单里的 app 字段必须与之一致，防止拿错清单
#define UPDATE_APP_ID            "ai_chat"

// 更新源基址（末尾必须带斜杠，清单与版本目录都相对它解析）
// 与其它 Qt 工具共用同一台服务器与端口，按应用标识分目录
#define UPDATE_BASE_URL          "http://39.107.30.119:8080/ai_chat/"

// 检查清单（latest.json 与 latest.json.sig）的网络超时（毫秒）
#define UPDATE_CHECK_TIMEOUT_MS  10000

// 清单与签名文件的字节上限：正常清单只有几百字节，超过即视为异常内容
#define UPDATE_MANIFEST_MAX_BYTES 65536

// 下载过程中连续无数据的停滞超时（毫秒），由下载器自行计时
#define UPDATE_STALL_TIMEOUT_MS  30000
