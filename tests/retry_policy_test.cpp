/**
 * @file        retry_policy_test.cpp
 * @brief       RetryPolicy 重试策略单元测试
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
#include "llm/retry_policy.h"

#include <QtTest/QtTest>

class RetryPolicyTest : public QObject {
    Q_OBJECT
private slots:
    /**
     * @brief       测试各错误码是否允许自动重试
     *
     */
    void retryable_codes();
    /**
     * @brief       测试重试次数上限与已输出内容门控
     *
     * @return      none
     * @doxygen_sig_fp d8193936b161f69a
     */
    void attempt_and_output_gate();
    /**
     * @brief       测试指数退避延迟、上限与抖动
     *
     * @return      none
     * @doxygen_sig_fp 44033139a6c7bb59
     */
    void delay_backoff_and_jitter();
};

/**
 * @brief       测试各错误码是否允许自动重试
 *
 * @return      none
 * @doxygen_sig_fp 284d0b00c02b5ebd
 */
void RetryPolicyTest::retryable_codes()
{
    using llm::LlmErrorCode;
    QVERIFY(llm::is_retryable_code(LlmErrorCode::RateLimit));
    QVERIFY(llm::is_retryable_code(LlmErrorCode::Server));
    QVERIFY(llm::is_retryable_code(LlmErrorCode::Timeout));
    QVERIFY(llm::is_retryable_code(LlmErrorCode::Transport));
    QVERIFY(llm::is_retryable_code(LlmErrorCode::StreamClosed));
    QVERIFY(llm::is_retryable_code(LlmErrorCode::EmptyResponse));
    QVERIFY(!llm::is_retryable_code(LlmErrorCode::Auth));
    QVERIFY(!llm::is_retryable_code(LlmErrorCode::Quota));
    QVERIFY(!llm::is_retryable_code(LlmErrorCode::InvalidRequest));
    QVERIFY(!llm::is_retryable_code(LlmErrorCode::ContextWindowExceeded));
    QVERIFY(!llm::is_retryable_code(LlmErrorCode::Aborted));
    QVERIFY(!llm::is_retryable_code(LlmErrorCode::ContentRefused));
}

/**
 * @brief       测试重试次数上限与已输出内容门控
 *
 * @return      none
 * @doxygen_sig_fp ac0d31d74c0a6aa8
 */
void RetryPolicyTest::attempt_and_output_gate()
{
    RetryPolicy policy;
    llm::LlmError err = llm::make_error(llm::LlmErrorCode::RateLimit);
    QVERIFY(policy.should_retry(err, 0, false));
    QVERIFY(policy.should_retry(err, 4, false));
    QVERIFY(!policy.should_retry(err, 5, false));
    QVERIFY(!policy.should_retry(err, 0, true));
    llm::LlmError auth = llm::make_error(llm::LlmErrorCode::Auth);
    QVERIFY(!policy.should_retry(auth, 0, false));
}

/**
 * @brief       测试指数退避延迟、上限与抖动
 *
 * @return      none
 * @doxygen_sig_fp 55c32b008a37a68d
 */
void RetryPolicyTest::delay_backoff_and_jitter()
{
    RetryPolicy policy;
    QCOMPARE(policy.delay_ms(0, 0.0), 450);
    QCOMPARE(policy.delay_ms(0, 0.5), 500);
    QCOMPARE(policy.delay_ms(0, 1.0), 550);
    QCOMPARE(policy.delay_ms(1, 0.5), 1000);
    QCOMPARE(policy.delay_ms(3, 0.5), 4000);
    QCOMPARE(policy.delay_ms(4, 0.5), 8000);
    QCOMPARE(policy.delay_ms(5, 0.5), 10000);
    // 上限 10 秒（抖动后仍不超过上限）
    QCOMPARE(policy.delay_ms(10, 1.0), 10000);
    QCOMPARE(policy.delay_ms(10, 0.0), 9000);
}

/**
 * @brief       运行重试策略测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 89455be1227f5cc8
 */
int run_retry_policy_tests(int argc, char **argv)
{
    RetryPolicyTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "retry_policy_test.moc"
