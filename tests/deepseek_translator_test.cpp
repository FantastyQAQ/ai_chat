/**
 * @file        deepseek_translator_test.cpp
 * @brief       DeepSeekTranslator 事件翻译单元测试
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
#include "llm/deepseek_translator.h"

#include <QtTest/QtTest>

namespace {

/**
 * @brief       向翻译器喂入单条事件并返回流式块
 *
 * @param[in,out] {tr} DeepSeekTranslator& 翻译器实例
 * @param[in]   {event} const QString& SSE 事件名
 * @param[in]   {json} const char* 事件 JSON 文本
 * @param[out]  {ok} bool* 解析是否成功（可空）
 * @return      本次事件翻译出的流式块列表
 * @doxygen_sig_fp 24396c68ef28fa80
 */
QVector<llm::StreamChunk> feed(DeepSeekTranslator &tr, const QString &event, const char *json,
                               bool *ok = nullptr)
{
    return tr.process_event(event, QString::fromUtf8(json), ok);
}

} // namespace

class DeepSeekTranslatorTest : public QObject {
    Q_OBJECT
private slots:
    /**
     * @brief       测试思考、签名、正文与引用增量事件翻译
     *
     */
    void text_thinking_signature_citations();
    /**
     * @brief       测试服务端工具调用与搜索结果块翻译
     *
     * @return      none
     * @doxygen_sig_fp 79df4537371931fb
     */
    void server_tool_blocks();
    /**
     * @brief       测试标题与 Token 用量事件翻译
     *
     * @return      none
     * @doxygen_sig_fp a21e373e92c7f5ac
     */
    void title_and_usage();
    /**
     * @brief       测试标题仅在正常结束时采用并去除空白
     *
     * @return      none
     * @doxygen_sig_fp 304235ddcd20e392
     */
    void title_requires_normal_stop_and_trims();
    /**
     * @brief       测试 refusal 时丢弃思考与正文块
     *
     * @return      none
     * @doxygen_sig_fp 345cfcef84171f62
     */
    void refusal_drops_text_and_thinking();
    /**
     * @brief       测试非法 JSON 事件返回解析错误
     *
     * @return      none
     * @doxygen_sig_fp cfa8722cefe86ffe
     */
    void malformed_json_reports_error();
    /**
     * @brief       测试 ping 与未知事件被忽略
     *
     * @return      none
     * @doxygen_sig_fp e90b21ee79e37bf5
     */
    void ping_and_unknown_ignored();
    /**
     * @brief       测试未收到 message_stop 前尚未结束
     *
     * @return      none
     * @doxygen_sig_fp e2ea6ec71293d0c4
     */
    void not_finished_before_message_stop();
};

/**
 * @brief       测试思考、签名、正文与引用增量事件翻译
 *
 * @return      none
 * @doxygen_sig_fp 7a75da8589813d91
 */
void DeepSeekTranslatorTest::text_thinking_signature_citations()
{
    DeepSeekTranslator tr;
    QVector<llm::StreamChunk> all;
    auto add = [&](const QVector<llm::StreamChunk> &c) { all += c; };

    add(feed(tr, QStringLiteral("message_start"),
             R"({"type":"message_start","message":{"id":"msg_1","usage":{"input_tokens":3}}})"));
    add(feed(tr, QStringLiteral("content_block_start"),
             R"({"type":"content_block_start","index":0,"content_block":{"type":"thinking","thinking":""}})"));
    add(feed(tr, QStringLiteral("content_block_delta"),
             R"({"type":"content_block_delta","index":0,"delta":{"type":"thinking_delta","thinking":"想一下"}})"));
    add(feed(tr, QStringLiteral("content_block_delta"),
             R"({"type":"content_block_delta","index":0,"delta":{"type":"signature_delta","signature":"sig123"}})"));
    add(feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":0})"));
    add(feed(tr, QStringLiteral("content_block_start"),
             R"({"type":"content_block_start","index":1,"content_block":{"type":"text","text":""}})"));
    add(feed(tr, QStringLiteral("content_block_delta"),
             R"({"type":"content_block_delta","index":1,"delta":{"type":"text_delta","text":"你好"}})"));
    add(feed(tr, QStringLiteral("content_block_delta"),
             R"({"type":"content_block_delta","index":1,"delta":{"type":"citations_delta","citation":{"type":"web_search_result_location","url":"https://a.com","title":"A","cited_text":"hi"}}})"));
    add(feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":1})"));
    add(feed(tr, QStringLiteral("message_delta"),
             R"({"type":"message_delta","delta":{"stop_reason":"end_turn","title":"标题A"},"usage":{"output_tokens":7}})"));
    add(feed(tr, QStringLiteral("message_stop"), R"({"type":"message_stop"})"));

    bool has_thinking = false, has_signature = false, has_text = false, has_citation = false;
    bool has_title = false, has_usage = false, has_stop = false;
    for (const auto &c : all) {
        if (c.type == llm::StreamChunkType::ThinkingDelta) has_thinking = true;
        if (c.type == llm::StreamChunkType::SignatureDelta) has_signature = true;
        if (c.type == llm::StreamChunkType::TextDelta) has_text = true;
        if (c.type == llm::StreamChunkType::CitationDelta) has_citation = true;
        if (c.type == llm::StreamChunkType::Title) has_title = (c.title == QStringLiteral("标题A"));
        if (c.type == llm::StreamChunkType::Usage) has_usage = (c.usage.outputTokens == 7);
        if (c.type == llm::StreamChunkType::MessageStop) has_stop = true;
    }
    QVERIFY(has_thinking);
    QVERIFY(has_signature);
    QVERIFY(has_text);
    QVERIFY(has_citation);
    QVERIFY(has_title);
    QVERIFY(has_usage);
    QVERIFY(has_stop);

    const auto blocks = tr.completed_blocks();
    QCOMPARE(blocks.size(), 2);
    QCOMPARE(blocks[0].type, QStringLiteral("thinking"));
    QCOMPARE(blocks[0].text, QStringLiteral("想一下"));
    QCOMPARE(blocks[0].signature, QStringLiteral("sig123"));
    QCOMPARE(blocks[1].type, QStringLiteral("text"));
    QCOMPARE(blocks[1].text, QStringLiteral("你好"));
    QCOMPARE(blocks[1].citations.size(), 1);
    QCOMPARE(blocks[1].citations.first().url, QStringLiteral("https://a.com"));
    QVERIFY(tr.is_finished());
    QCOMPARE(tr.title(), QStringLiteral("标题A"));
    QCOMPARE(tr.usage().outputTokens, 7);
    QCOMPARE(tr.usage().inputTokens, 3);
}

/**
 * @brief       测试标题仅在 end_turn/max_tokens 时采用并去除首尾空白
 *
 * @return      none
 * @doxygen_sig_fp cd4a7f293e82b499
 */
void DeepSeekTranslatorTest::title_requires_normal_stop_and_trims()
{
    DeepSeekTranslator refused;
    const auto refused_chunks = feed(
        refused, QStringLiteral("message_delta"),
        R"({"type":"message_delta","delta":{"stop_reason":"refusal","title":"拒绝标题"}})");
    bool got_title = false;
    for (const auto &c : refused_chunks)
        got_title = got_title || c.type == llm::StreamChunkType::Title;
    QVERIFY(!got_title);
    QVERIFY(refused.title().isEmpty());

    DeepSeekTranslator trimmed;
    const auto trimmed_chunks = feed(
        trimmed, QStringLiteral("message_delta"),
        R"({"type":"message_delta","delta":{"stop_reason":"end_turn","title":"  标题B  "}})");
    got_title = false;
    for (const auto &c : trimmed_chunks) {
        if (c.type == llm::StreamChunkType::Title) {
            got_title = true;
            QCOMPARE(c.title, QStringLiteral("标题B"));
        }
    }
    QVERIFY(got_title);
    QCOMPARE(trimmed.title(), QStringLiteral("标题B"));
}

/**
 * @brief       测试服务端工具调用与搜索结果块翻译
 *
 * @return      none
 * @doxygen_sig_fp f72ff702de22ef97
 */
void DeepSeekTranslatorTest::server_tool_blocks()
{
    DeepSeekTranslator tr;
    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":0,"content_block":{"type":"server_tool_use","id":"tu_1","name":"deepseek_web_search","kind":"search","input":{}}})");
    feed(tr, QStringLiteral("content_block_delta"),
         R"({"type":"content_block_delta","index":0,"delta":{"type":"input_json_delta","partial_json":"{\"kind\":\"search\","}})");
    feed(tr, QStringLiteral("content_block_delta"),
         R"({"type":"content_block_delta","index":0,"delta":{"type":"input_json_delta","partial_json":"\"query\":\"qt 6\"}"}})");
    feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":0})");

    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":1,"content_block":{"type":"web_search_tool_result","tool_use_id":"tu_1","content":[{"type":"web_search_result","title":"Qt","url":"https://qt.io","snippet":"snip","site_name":"Qt","site_icon":"","page_age":"2026-01-01"}]}})");
    feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":1})");

    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":2,"content_block":{"type":"server_tool_use","id":"tu_2","name":"deepseek_read_url","kind":"read_link","input":{"url":"https://example.com"}}})");
    feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":2})");

    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":3,"content_block":{"type":"web_fetch_tool_result","tool_use_id":"tu_2","content":{"type":"web_fetch_result","url":"https://example.com","content":{"title":"Example","text":"body text"},"published_at":"2026-02-02","signature":"fetchsig"}}})");
    feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":3})");

    const auto blocks = tr.completed_blocks();
    QCOMPARE(blocks.size(), 4);
    QCOMPARE(blocks[0].type, QStringLiteral("server_tool_use"));
    QCOMPARE(blocks[0].input.value(QStringLiteral("query")).toString(), QStringLiteral("qt 6"));
    QCOMPARE(blocks[0].kind, QStringLiteral("search"));
    QCOMPARE(blocks[1].type, QStringLiteral("web_search_tool_result"));
    QCOMPARE(blocks[1].results.size(), 1);
    QCOMPARE(blocks[1].results.first().siteName, QStringLiteral("Qt"));
    QCOMPARE(blocks[1].results.first().url, QStringLiteral("https://qt.io"));
    QCOMPARE(blocks[2].type, QStringLiteral("server_tool_use"));
    QCOMPARE(blocks[2].kind, QStringLiteral("read_link"));
    QCOMPARE(blocks[3].type, QStringLiteral("web_fetch_tool_result"));
    QVERIFY(!blocks[3].isError);
    QCOMPARE(blocks[3].fetch.title, QStringLiteral("Example"));
    QCOMPARE(blocks[3].fetch.text, QStringLiteral("body text"));
    QCOMPARE(blocks[3].fetch.publishedAt, QStringLiteral("2026-02-02"));
    QCOMPARE(blocks[3].resultSignature, QStringLiteral("fetchsig"));
}

/**
 * @brief       测试标题与 Token 用量事件翻译
 *
 * @return      none
 * @doxygen_sig_fp c699eaa9fe099347
 */
void DeepSeekTranslatorTest::title_and_usage()
{
    DeepSeekTranslator tr;
    const auto chunks = feed(tr, QStringLiteral("message_delta"),
                             R"({"type":"message_delta","delta":{"stop_reason":"end_turn","title":{"title":"自动标题"}},"usage":{"input_tokens":10,"output_tokens":5}})",
                             nullptr);
    bool has_title = false, has_usage = false;
    for (const auto &c : chunks) {
        if (c.type == llm::StreamChunkType::Title)
            has_title = (c.title == QStringLiteral("自动标题"));
        if (c.type == llm::StreamChunkType::Usage)
            has_usage = (c.usage.inputTokens == 10 && c.usage.outputTokens == 5);
    }
    QVERIFY(has_title);
    QVERIFY(has_usage);
    QCOMPARE(tr.title(), QStringLiteral("自动标题"));
    QCOMPARE(tr.stop_reason(), QStringLiteral("end_turn"));
}

/**
 * @brief       测试 refusal 时丢弃思考与正文块
 *
 * @return      none
 * @doxygen_sig_fp 869f25448551b080
 */
void DeepSeekTranslatorTest::refusal_drops_text_and_thinking()
{
    DeepSeekTranslator tr;
    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":0,"content_block":{"type":"thinking","thinking":""}})");
    feed(tr, QStringLiteral("content_block_delta"),
         R"({"type":"content_block_delta","index":0,"delta":{"type":"thinking_delta","thinking":"想想"}})");
    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":1,"content_block":{"type":"text","text":""}})");
    feed(tr, QStringLiteral("content_block_delta"),
         R"({"type":"content_block_delta","index":1,"delta":{"type":"text_delta","text":"不能回答"}})");
    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":2,"content_block":{"type":"server_tool_use","id":"tu_r","name":"deepseek_read_url","kind":"read_link","input":{"url":"https://e.com"}}})");
    feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":2})");
    feed(tr, QStringLiteral("content_block_start"),
         R"({"type":"content_block_start","index":3,"content_block":{"type":"web_fetch_tool_result","tool_use_id":"tu_r","content":{"type":"web_fetch_result","url":"https://e.com","content":{"title":"E","text":"x"},"signature":"sigE"}}})");
    feed(tr, QStringLiteral("content_block_stop"), R"({"type":"content_block_stop","index":3})");
    feed(tr, QStringLiteral("message_delta"),
         R"({"type":"message_delta","delta":{"stop_reason":"refusal"}})");
    feed(tr, QStringLiteral("message_stop"), R"({"type":"message_stop"})");

    QVERIFY(tr.is_refused());
    QCOMPARE(tr.stop_reason(), QStringLiteral("refusal"));
    const auto blocks = tr.completed_blocks();
    QCOMPARE(blocks.size(), 2);
    QCOMPARE(blocks[0].type, QStringLiteral("server_tool_use"));
    QCOMPARE(blocks[1].type, QStringLiteral("web_fetch_tool_result"));
}

/**
 * @brief       测试非法 JSON 事件返回解析错误
 *
 * @return      none
 * @doxygen_sig_fp 4565228b54e6f9d4
 */
void DeepSeekTranslatorTest::malformed_json_reports_error()
{
    DeepSeekTranslator tr;
    bool ok = true;
    QString error;
    tr.process_event(QStringLiteral("message_start"), QStringLiteral("{bad"), &ok, &error);
    QVERIFY(!ok);
    QVERIFY(!error.isEmpty());
}

/**
 * @brief       测试 ping 与未知事件被忽略
 *
 * @return      none
 * @doxygen_sig_fp 09e76befb8a0fc32
 */
void DeepSeekTranslatorTest::ping_and_unknown_ignored()
{
    DeepSeekTranslator tr;
    bool ok = true;
    QVERIFY(tr.process_event(QStringLiteral("ping"), QStringLiteral("{\"type\":\"ping\"}"), &ok).isEmpty());
    QVERIFY(ok);
    QVERIFY(tr.process_event(QStringLiteral("some_new_event"), QStringLiteral("{\"type\":\"some_new_event\"}"), &ok).isEmpty());
    QVERIFY(ok);
}

/**
 * @brief       测试未收到 message_stop 前尚未结束
 *
 * @return      none
 * @doxygen_sig_fp 4bdd5630e7880547
 */
void DeepSeekTranslatorTest::not_finished_before_message_stop()
{
    DeepSeekTranslator tr;
    feed(tr, QStringLiteral("message_start"), R"({"type":"message_start"})");
    QVERIFY(!tr.is_finished());
}

/**
 * @brief       运行 DeepSeekTranslator 测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp afaf2b3f00aa6203
 */
int run_deepseek_translator_tests(int argc, char **argv)
{
    DeepSeekTranslatorTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "deepseek_translator_test.moc"
