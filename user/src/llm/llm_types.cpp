/**
 * @file        llm_types.cpp
 * @brief       LLM 通用数据类型的元类型注册实现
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
#include "llm/llm_error.h"
#include "llm/llm_types.h"

#include <QMetaType>

namespace llm {

/**
 * @brief       注册供跨线程队列连接使用的元类型
 *
 * @return      none
 * @doxygen_sig_fp ec2f1ba4e3dc8ff8
 */
void register_meta_types()
{
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    qRegisterMetaType<StreamChunk>("llm::StreamChunk");
    qRegisterMetaType<MessageBlock>("llm::MessageBlock");
    qRegisterMetaType<LlmError>("llm::LlmError");
    qRegisterMetaType<MessageAttachment>("llm::MessageAttachment");
    qRegisterMetaType<Usage>("llm::Usage");
}

} // namespace llm
