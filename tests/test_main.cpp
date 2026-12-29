/**
 * @file        test_main.cpp
 * @brief       测试入口：按 AI_CHAT_TEST_SUITE 汇总运行各测试套件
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
#include <QApplication>
#include <QString>

#include <cstdio>

/**
 * @brief       运行 SSE 解析测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 5c61e5f17a2738a1
 */
int run_sse_parser_tests(int argc, char **argv);
/**
 * @brief       运行 DeepSeekTranslator 测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp afaf2b3f00aa6203
 */
int run_deepseek_translator_tests(int argc, char **argv);
/**
 * @brief       运行请求序列化测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 7a6e601f09663b69
 */
int run_request_serialization_tests(int argc, char **argv);
/**
 * @brief       运行重试策略测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 89455be1227f5cc8
 */
int run_retry_policy_tests(int argc, char **argv);
/**
 * @brief       运行附件规则测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 29d5819111c3b02c
 */
int run_attachment_rules_tests(int argc, char **argv);

/**
 * @brief       运行历史会话导入导出测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 50dca8f9b1ea24a0
 */
int run_history_archive_tests(int argc, char **argv);

/**
 * @brief       运行模型提供商测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 374f4a9adb4defd7
 */
int run_provider_tests(int argc, char **argv);

/**
 * @brief       运行数据目录迁移测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 033fef884d289fc1
 */
int run_data_dir_tests(int argc, char **argv);

/**
 * @brief       运行聊天控制器测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 6f9defe5359fcf34
 */
int run_chat_controller_tests(int argc, char **argv);

/**
 * @brief       运行实时 Token 统计测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp ada2b5c954a0c820
 */
int run_token_stats_tests(int argc, char **argv);

// 可通过环境变量 AI_CHAT_TEST_SUITE 指定单个测试套件：
// sse / translator / serialization / retry / attachment / history / provider / data_dir / controller / token_stats。
// 不设置时依次运行全部套件。scripts\build_tests.bat 用该变量逐套件收集 QtTest 输出。
/**
 * @brief       测试入口：按 AI_CHAT_TEST_SUITE 运行指定或全部测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试状态码
 * @doxygen_sig_fp 11657b5d9daa6346
 */
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const QString suite = qEnvironmentVariable("AI_CHAT_TEST_SUITE");
    int status = 0;
    if (suite.isEmpty() || suite == QLatin1String("sse"))
        status |= run_sse_parser_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("translator"))
        status |= run_deepseek_translator_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("serialization"))
        status |= run_request_serialization_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("retry"))
        status |= run_retry_policy_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("attachment"))
        status |= run_attachment_rules_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("history"))
        status |= run_history_archive_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("provider"))
        status |= run_provider_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("data_dir"))
        status |= run_data_dir_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("controller"))
        status |= run_chat_controller_tests(argc, argv);
    if (suite.isEmpty() || suite == QLatin1String("token_stats"))
        status |= run_token_stats_tests(argc, argv);
    std::fprintf(stderr, "test exit status: %d\n", status);
    return status;
}
