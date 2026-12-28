/**
 * @file        sse_parser_test.cpp
 * @brief       SseParser SSE 增量解析单元测试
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
#include "llm/sse_parser.h"

#include <QtTest/QtTest>

class SseParserTest : public QObject {
    Q_OBJECT
private slots:
    /**
     * @brief       测试基本 SSE 帧解析
     *
     */
    void frames_basic();
    /**
     * @brief       测试 CRLF 与 CR 换行分帧
     *
     * @return      none
     * @doxygen_sig_fp 2965afeb4e8164c9
     */
    void crlf_and_cr_line_endings();
    /**
     * @brief       测试多行 data 字段拼接
     *
     * @return      none
     * @doxygen_sig_fp 238776f5a9ddb304
     */
    void multiline_data_fields();
    /**
     * @brief       测试注释行忽略与 ping 事件
     *
     * @return      none
     * @doxygen_sig_fp d7ee6fc8291a3328
     */
    void comments_and_ping();
    /**
     * @brief       测试跨分片到达的帧缓冲拼接
     *
     * @return      none
     * @doxygen_sig_fp f34927a84b5a272c
     */
    void split_across_chunks();
    /**
     * @brief       测试末尾 CR 等待下一分片
     *
     * @return      none
     * @doxygen_sig_fp f3c10237cae04fcc
     */
    void trailing_cr_waits_for_next_chunk();
    /**
     * @brief       测试未完整帧在结束后丢弃
     *
     * @return      none
     * @doxygen_sig_fp 0399cba3e58a4f4b
     */
    void incomplete_frame_discarded();
    /**
     * @brief       测试未知 SSE 字段被忽略
     *
     * @return      none
     * @doxygen_sig_fp 2e804efb7261b8f5
     */
    void unknown_fields_ignored();
    /**
     * @brief       测试事件派发后 event 类型复位
     *
     * @return      none
     * @doxygen_sig_fp de5e78c6e3cfd7a0
     */
    void event_type_reset_after_dispatch();
    /**
     * @brief       测试末尾单独 CR 空行在 finish 时补派发
     *
     * @return      none
     * @doxygen_sig_fp a3ddb6d0050aecd8
     */
    void trailing_cr_blank_line_dispatches_at_finish();
};

/**
 * @brief       测试基本 SSE 帧解析
 *
 * @return      none
 * @doxygen_sig_fp 4d1492270698c9c7
 */
void SseParserTest::frames_basic()
{
    SseParser p;
    const auto events = p.feed("event: message\ndata: {\"a\":1}\n\n");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().type, QStringLiteral("message"));
    QCOMPARE(events.first().data, QStringLiteral("{\"a\":1}"));
}

/**
 * @brief       测试 CRLF 与 CR 换行分帧
 *
 * @return      none
 * @doxygen_sig_fp 15e4c702837a917a
 */
void SseParserTest::crlf_and_cr_line_endings()
{
    SseParser p;
    const auto events = p.feed("data: a\r\n\r\ndata: b\r\rdata: c\n\n");
    QCOMPARE(events.size(), 3);
    QCOMPARE(events[0].data, QStringLiteral("a"));
    QCOMPARE(events[1].data, QStringLiteral("b"));
    QCOMPARE(events[2].data, QStringLiteral("c"));
}

/**
 * @brief       测试多行 data 字段拼接
 *
 * @return      none
 * @doxygen_sig_fp 764c6beb04b61379
 */
void SseParserTest::multiline_data_fields()
{
    SseParser p;
    const auto events = p.feed("data: line1\ndata: line2\ndata:\n\n");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().data, QStringLiteral("line1\nline2\n"));
}

/**
 * @brief       测试注释行忽略与 ping 事件
 *
 * @return      none
 * @doxygen_sig_fp 22551fe0b3750988
 */
void SseParserTest::comments_and_ping()
{
    SseParser p;
    const auto events = p.feed(": keepalive\n\nevent: ping\ndata: {}\n\n: another\ndata: x\n\n");
    QCOMPARE(events.size(), 2);
    QCOMPARE(events[0].type, QStringLiteral("ping"));
    QCOMPARE(events[0].data, QStringLiteral("{}"));
    QCOMPARE(events[1].type, QStringLiteral("message"));
    QCOMPARE(events[1].data, QStringLiteral("x"));
}

/**
 * @brief       测试跨分片到达的帧缓冲拼接
 *
 * @return      none
 * @doxygen_sig_fp 97d0663cd5c727d0
 */
void SseParserTest::split_across_chunks()
{
    SseParser p;
    QVERIFY(p.feed("event: conten").isEmpty());
    QVERIFY(p.feed("t_block_delta\ndata: {\"te").isEmpty());
    const auto events = p.feed("xt\":\"hi\"}\n\n");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().type, QStringLiteral("content_block_delta"));
    QCOMPARE(events.first().data, QStringLiteral("{\"text\":\"hi\"}"));
}

/**
 * @brief       测试末尾 CR 等待下一分片
 *
 * @return      none
 * @doxygen_sig_fp 953895b605916b92
 */
void SseParserTest::trailing_cr_waits_for_next_chunk()
{
    SseParser p;
    QVERIFY(p.feed("data: a\r").isEmpty());
    const auto events = p.feed("\n\r\n");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().data, QStringLiteral("a"));
}

/**
 * @brief       测试未完整帧在结束后丢弃
 *
 * @return      none
 * @doxygen_sig_fp 2afc0c307fdc9050
 */
void SseParserTest::incomplete_frame_discarded()
{
    SseParser p;
    QVERIFY(p.feed("data: partial\n").isEmpty());
    p.finish();
    QVERIFY(p.feed("\n").isEmpty()); // finish 后残留帧已丢弃
    const auto events = p.feed("data: next\n\n");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().data, QStringLiteral("next"));
}

/**
 * @brief       测试未知 SSE 字段被忽略
 *
 * @return      none
 * @doxygen_sig_fp 166f162ac27b6958
 */
void SseParserTest::unknown_fields_ignored()
{
    SseParser p;
    const auto events = p.feed("id: 42\nretry: 1000\nfoo: bar\ndata: z\n\n");
    QCOMPARE(events.size(), 1);
    QCOMPARE(events.first().data, QStringLiteral("z"));
    QCOMPARE(events.first().type, QStringLiteral("message"));
}

/**
 * @brief       测试事件派发后 event 类型复位
 *
 * @return      none
 * @doxygen_sig_fp f662478a6e6dd5fb
 */
void SseParserTest::event_type_reset_after_dispatch()
{
    SseParser p;
    const auto events = p.feed("event: custom\ndata: one\n\ndata: two\n\n");
    QCOMPARE(events.size(), 2);
    QCOMPARE(events[0].type, QStringLiteral("custom"));
    QCOMPARE(events[1].type, QStringLiteral("message"));
}

/**
 * @brief       测试末尾单独 CR 构成空行时 finish 补派发最后一帧
 *
 * @return      none
 * @doxygen_sig_fp 46efba1a6ee67566
 */
void SseParserTest::trailing_cr_blank_line_dispatches_at_finish()
{
    SseParser p;
    const auto initial = p.feed("event: message_stop\ndata: {\"type\":\"message_stop\"}\r\n\r");
    QVERIFY(initial.isEmpty());
    QVERIFY(p.has_pending()); // 末尾单独 \r 仍按待定 CRLF 留在缓冲中

    const auto tail = p.finish();
    QCOMPARE(tail.size(), 1);
    QCOMPARE(tail.first().type, QStringLiteral("message_stop"));
    QCOMPARE(tail.first().data, QStringLiteral("{\"type\":\"message_stop\"}"));
    QVERIFY(!p.has_pending());

    // data: incomplete\r 末尾的 \r 只结束 data 行，尚未形成空行，finish 时应丢弃
    SseParser p2;
    QVERIFY(p2.feed("data: incomplete\r").isEmpty());
    QVERIFY(p2.finish().isEmpty());
    QVERIFY(!p2.has_pending());
}

/**
 * @brief       运行 SSE 解析测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 5c61e5f17a2738a1
 */
int run_sse_parser_tests(int argc, char **argv)
{
    SseParserTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "sse_parser_test.moc"