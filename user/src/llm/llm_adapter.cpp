/**
 * @file        llm_adapter.cpp
 * @brief       LLM 适配器基类实现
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
#include "llm/llm_adapter.h"

/**
 * @brief       构造适配器基类
 *
 * @param[in]   {parent} QObject* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 4b8400861432ac02
 */
LlmAdapter::LlmAdapter(QObject *parent)
    : QObject(parent)
{
    llm::register_meta_types();
}

/**
 * @brief       析构 LlmAdapter 对象
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 3d5fb51b2af6fef2
 */
LlmAdapter::~LlmAdapter() = default;
