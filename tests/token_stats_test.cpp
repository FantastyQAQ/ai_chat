/**
 * @file        token_stats_test.cpp
 * @brief       实时 Token 统计测试：BPE 分词、增量一致性、追踪器与 DSML 还原
 * @author      lch
 * @version     1.0
 * @date        20261229
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261229    <td>1.0       <td>lch       <td>创建（移植自 dsh-live-token-stats 插件测试）
 * </table>
 */
#include "deepseek_tokenizer.h"
#include "theme.h"
#include "token_stats_line.h"
#include "token_stats_tracker.h"

#include <QToolButton>
#include <QtTest/QtTest>

class TokenStatsTest : public QObject {
    Q_OBJECT
private slots:
    void bpe_counts_match_reference();
    /**
     * @brief       验证逐帧增量切分与整段一次性切分逐 token 一致
     *
     * @return      none
     * @doxygen_sig_fp 8571047a3e02b2e1
     */
    void incremental_feeds_match_whole_text();
    /**
     * @brief       验证 JSON 反转义跨帧悬空尾部处理
     *
     * @return      none
     * @doxygen_sig_fp 9fc5438f3e8a1fba
     */
    void unescape_handles_cross_frame_tails();
    /**
     * @brief       验证 DSML 工具调用还原器输出与插件一致的参数结构
     *
     * @return      none
     * @doxygen_sig_fp 8a092d2f5295a558
     */
    void dsml_formatter_restores_tool_call();
    /**
     * @brief       验证追踪器的首字延迟、实时速度、停顿与结算统计
     *
     * @return      none
     * @doxygen_sig_fp f1705c96adcd75ba
     */
    void tracker_reports_live_and_settled_stats();
    /**
     * @brief       验证状态带胶囊在生成中、空闲与空态下的外显文本
     *
     * @return      none
     * @doxygen_sig_fp d23bb88c984df065
     */
    void stats_line_renders_live_and_idle();
    /**
     * @brief       验证会话统计胶囊与 Token 用量胶囊的外显文本
     *
     * @return      none
     * @doxygen_sig_fp 8b80d4afd192a748
     */
    void stats_line_renders_session_and_usage_pills();
    /**
     * @brief       验证主题可在运行期即时切换并在切回浅色时还原原始样式
     *
     * @return      none
     * @doxygen_sig_fp eedf388aa558dbd2
     */
    void theme_live_switches_and_restores_styles();
};

/**
 * @brief       验证 BPE 分词计数与插件黄金对照用例一致
 *
 * @return      none
 * @doxygen_sig_fp 19e99b178bfb0d03
 */
void TokenStatsTest::bpe_counts_match_reference()
{
    const DeepSeekTokenizer &tok = DeepSeekTokenizer::instance();
    QCOMPARE(tok.token_count(QString()), 0);
    QCOMPARE(tok.token_count(QStringLiteral("hello")), 1);
    QCOMPARE(tok.token_count(QStringLiteral("习近平新时代中国特色社会主义思想")), 1);
    QCOMPARE(tok.token_count(QStringLiteral(" -")), 1);
    QCOMPARE(tok.token_count(QStringLiteral("</think>")), 1);
    QCOMPARE(tok.token_count(QStringLiteral("<｜DSML｜ calls>")), 4);

    // 真实混合长句重复 100 次，覆盖增量截断路径，官方 V4-Flash 计数为 5600
    const QString sentence = QStringLiteral(
        "深度学习的 Tokenizer 需要高效处理中英文混排，比如把 Hello, 你好 这样的文本正确切分，"
        "同时保持字节级 BPE 的无损对齐。代码片段也应被精确计数：let x = 42; return x + 1;");
    const QString long_text = sentence.repeated(100);
    QCOMPARE(tok.token_count(long_text), 5600);
}

/**
 * @brief       验证逐帧增量切分与整段一次性切分逐 token 一致
 *
 * @return      none
 * @doxygen_sig_fp b1d5c39a1387b265
 */
void TokenStatsTest::incremental_feeds_match_whole_text()
{
    const DeepSeekTokenizer &tok = DeepSeekTokenizer::instance();
    const QStringList samples = {
        QStringLiteral("hello world"),
        QStringLiteral("深度学习的 Tokenizer 需要高效处理中英文混排，比如把 Hello, 你好 这样的文本正确切分。"),
        QStringLiteral("<｜begin▁of▁sentence｜>测试<｜place▁holder▁no▁0｜>结束"),
        QStringLiteral("a\r\nb\nc\td  - 12345"),
        QStringLiteral("<｜DSML｜ calls>"),
    };
    for (const QString &text : samples) {
        TokenIncrementalState state;
        int pos = 0;
        int step = 1;
        while (pos < text.size()) {
            const QString frame = text.mid(pos, step);
            state = tok.incremental_feed(state, frame).state;
            pos += frame.size();
            step = (step % 3) + 1;
        }
        QCOMPARE(tok.incremental_total(state), tok.token_count(text));
    }
}

/**
 * @brief       验证 JSON 反转义跨帧悬空尾部处理
 *
 * @return      none
 * @doxygen_sig_fp 3c852e465b4ef1b9
 */
void TokenStatsTest::unescape_handles_cross_frame_tails()
{
    TokenUnescapeState state;
    QCOMPARE(unescape_feed(&state, QStringLiteral("a\\")), QStringLiteral("a"));
    QCOMPARE(state.tail, QStringLiteral("\\"));
    QCOMPARE(unescape_feed(&state, QStringLiteral("n")), QStringLiteral("\n"));
    QVERIFY(state.tail.isEmpty());
    QCOMPARE(unescape_feed(&state, QStringLiteral("\\u12")), QString());
    QCOMPARE(state.tail, QStringLiteral("\\u12"));
    QCOMPARE(unescape_feed(&state, QStringLiteral("34ok")), QString(QChar(0x1234)) + QStringLiteral("ok"));
    QVERIFY(state.tail.isEmpty());
    QCOMPARE(unescape_feed(&state, QStringLiteral("\\x")), QStringLiteral("\\x"));
}

/**
 * @brief       验证 DSML 工具调用还原器输出与插件一致的参数结构
 *
 * @return      none
 * @doxygen_sig_fp 38c775299900b384
 */
void TokenStatsTest::dsml_formatter_restores_tool_call()
{
    DsmlToolCallFormatter fmt;
    const QString p1 = fmt.feed(QStringLiteral("call_1"), QStringLiteral("search"),
                                QStringLiteral("{\"query\":\"hi\"}"));
    QVERIFY(p1.contains(QStringLiteral("<｜DSML｜ calls>")));
    QVERIFY(p1.contains(QStringLiteral("<｜DSML｜ invoke name=\"search\">")));
    QVERIFY(p1.contains(QStringLiteral("<｜DSML｜ parameter name=\"query\" string=\"true\">hi</｜DSML｜ parameter>")));
    const QString p2 = fmt.feed(QStringLiteral("call_1"), QStringLiteral("search"), QStringLiteral(""));
    Q_UNUSED(p2);
    QCOMPARE(fmt.close_container(), QStringLiteral("</｜DSML｜ calls>"));
}

/**
 * @brief       验证追踪器的首字延迟、实时速度、停顿与结算统计
 *
 * @return      none
 * @doxygen_sig_fp e499bce31b0d61ab
 */
void TokenStatsTest::tracker_reports_live_and_settled_stats()
{
    TokenStatsTracker tracker;
    tracker.begin_step(1000);
    TokenStatsDelta first;
    first.kind = TokenStatsDelta::Kind::Text;
    first.text = QStringLiteral("你好");
    tracker.fold_delta(first, 1200);
    TokenStatsDelta second;
    second.kind = TokenStatsDelta::Kind::Text;
    second.text = QStringLiteral(" hello");
    tracker.fold_delta(second, 1600);

    const LiveTokenStatsSnapshot live = tracker.snapshot(1700);
    QVERIFY(live.generating);
    QVERIFY(live.has_first_token);
    QCOMPARE(live.first_token_delay_ms, 200);
    QVERIFY(live.has_rate);
    QVERIFY(live.rate > 0);
    QVERIFY(live.has_avg);
    QVERIFY(live.output_tokens > 0);
    QCOMPARE(live.stall_ms, 400); // 1200 到 1600 间隔 400ms 达到停顿阈值

    tracker.fold_usage(3);
    tracker.end_step(2000);
    const LiveTokenStatsSnapshot idle = tracker.snapshot(2100);
    QVERIFY(!idle.generating);
    QVERIFY(idle.last_settled.valid);
    QVERIFY(idle.last_settled.has_actual);
    QCOMPARE(idle.last_settled.actual_tokens, 3);
    QVERIFY(idle.last_settled.has_estimated);
    QCOMPARE(idle.last_settled.start_ms, 1000);
    QCOMPARE(idle.last_settled.end_ms, 2000);
    QVERIFY(idle.last_settled.has_first_token);
    QCOMPARE(idle.last_settled.first_token_ms, 1200);
}

/**
 * @brief       验证状态带胶囊在生成中、空闲与空态下的外显文本
 *
 * @return      none
 * @doxygen_sig_fp 628abf554e3f006e
 */
void TokenStatsTest::stats_line_renders_live_and_idle()
{
    TokenStatsLine line;
    QToolButton *pill = line.findChild<QToolButton *>(QStringLiteral("tokenStatsPill"));
    QVERIFY(pill != nullptr);
    // 空态占位
    QCOMPARE(pill->text(), QStringLiteral("发起对话后显示实时速度 / 输出 / 首字延迟"));

    LiveTokenStatsSnapshot live;
    live.generating = true;
    live.has_active = true;
    live.step_start_ms = 1000;
    live.has_first_token = true;
    live.first_token_delay_ms = 1200;
    live.has_output = true;
    live.output_tokens = 2123;
    live.exact = false;
    live.has_rate = true;
    live.rate = 53.0;
    live.stall_ms = 2500;
    live.has_avg = true;
    live.avg_tps = 40.3;
    line.set_snapshot(live);
    QCOMPARE(pill->text(), QStringLiteral("~53.0 tok/s · ~2,123 token"));

    LiveTokenStatsSnapshot idle;
    idle.last_settled.valid = true;
    idle.last_settled.start_ms = 1000;
    idle.last_settled.end_ms = 5936;
    idle.last_settled.has_first_token = true;
    idle.last_settled.first_token_ms = 3100;
    idle.last_settled.has_actual = true;
    idle.last_settled.actual_tokens = 711;
    idle.last_settled.has_estimated = true;
    idle.last_settled.estimated_tokens = 710;
    line.set_snapshot(idle);
    QCOMPARE(pill->text(), QStringLiteral("144.0 tok/s · 711 token"));
}

/**
 * @brief       验证会话统计胶囊与 Token 用量胶囊的外显文本
 *
 * @return      none
 * @doxygen_sig_fp b79390ef7ecb02c7
 */
void TokenStatsTest::stats_line_renders_session_and_usage_pills()
{
    TokenStatsLine line;
    QToolButton *activity = line.findChild<QToolButton *>(QStringLiteral("activityStatsPill"));
    QToolButton *usage = line.findChild<QToolButton *>(QStringLiteral("usageStatsPill"));
    QVERIFY(activity != nullptr);
    QVERIFY(usage != nullptr);
    // 空会话时两个原生统计胶囊不显示（测试中父控件未 show，用 isHidden 判断显隐状态）
    QVERIFY(activity->isHidden());
    QVERIFY(usage->isHidden());

    LiveTokenStatsSnapshot snap;
    snap.session_stats.turns = 4;
    snap.session_stats.steps = 34;
    snap.session_stats.llm_ms = 12000;
    snap.session_stats.tool_ms = 3000;
    snap.session_stats.ttft_ms = 6000;
    snap.session_stats.ttft_steps = 4;
    snap.session_stats.decode_ms = 1000000;
    snap.session_stats.decode_tokens = 164000;
    snap.token_usage.uncached_input_tokens = 100000;
    snap.token_usage.cache_read_tokens = 900000;
    snap.token_usage.output_tokens = 5600000;
    line.set_snapshot(snap);
    QVERIFY(!activity->isHidden());
    QVERIFY(!usage->isHidden());
    QCOMPARE(activity->text(), QStringLiteral("4 轮 34 步 · 164 tok/s"));
    QCOMPARE(usage->text(), QStringLiteral("6.6M tok · 缓存命中 90%"));

    // 无统计时不显示活动胶囊
    LiveTokenStatsSnapshot empty;
    line.set_snapshot(empty);
    QVERIFY(activity->isHidden());
    QVERIFY(usage->isHidden());
}

/**
 * @brief       验证主题可在运行期即时切换并在切回浅色时还原原始样式
 *
 * @return      none
 * @doxygen_sig_fp 5566f704e5f242ad
 */
void TokenStatsTest::theme_live_switches_and_restores_styles()
{
    QWidget widget;
    widget.setStyleSheet(QStringLiteral("background:#ffffff;color:#1f2328;"));
    const QString light_sheet = widget.styleSheet();
    Theme::set_dark(false);
    Theme::set_dark(true);
    QVERIFY(Theme::is_dark());
    QVERIFY(widget.styleSheet().contains(QStringLiteral("#0d1117")));
    QVERIFY(widget.styleSheet().contains(QStringLiteral("#e6edf3")));
    Theme::set_dark(false);
    QVERIFY(!Theme::is_dark());
    QCOMPARE(widget.styleSheet(), light_sheet);
}

/**
 * @brief       运行实时 Token 统计测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp ada2b5c954a0c820
 */
int run_token_stats_tests(int argc, char **argv)
{
    TokenStatsTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "token_stats_test.moc"
