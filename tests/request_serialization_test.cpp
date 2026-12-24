/**
 * @file        request_serialization_test.cpp
 * @brief       DeepSeekAdapter 请求序列化单元测试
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
#include "llm/deepseek_adapter.h"

#include <QDate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest/QtTest>

namespace {

/**
 * @brief       构造测试用附件对象
 *
 * @param[in]   {id} const QString& 附件 ID
 * @param[in]   {name} const QString& 附件名称
 * @param[in]   {image} bool 是否为图片
 * @param[in]   {serverId} const QString& 服务端文件 ID
 * @return      构造出的附件对象
 * @doxygen_sig_fp 8c44d602a863fc33
 */
llm::MessageAttachment make_attachment(const QString &id, const QString &name, bool image,
                                       const QString &serverId)
{
    llm::MessageAttachment a;
    a.id = id;
    a.name = name;
    a.isImage = image;
    a.serverId = serverId;
    a.size = 100;
    return a;
}

} // namespace

class RequestSerializationTest : public QObject {
    Q_OBJECT
private slots:
    /**
     * @brief       测试历史消息回放与 latest_reminder 注入
     *
     */
    void history_replay_and_reminder();
    /**
     * @brief       测试附件块、beta 请求头与请求头字段
     *
     * @return      none
     * @doxygen_sig_fp 42f9c447fb4df9d3
     */
    void attachments_and_beta_header();
    /**
     * @brief       测试请求体模型、思考、搜索与标题开关
     *
     * @return      none
     * @doxygen_sig_fp e578ad5a47188f37
     */
    void request_body_switches();
};

/**
 * @brief       测试历史消息回放与 latest_reminder 注入
 *
 * @return      none
 * @doxygen_sig_fp aa7ac87e685f739d
 */
void RequestSerializationTest::history_replay_and_reminder()
{
    QVector<llm::Message> history;

    llm::Message u1;
    u1.role = QStringLiteral("user");
    u1.text = QStringLiteral("第一问");
    history.append(u1);

    llm::Message a1;
    a1.role = QStringLiteral("assistant");
    a1.status = QStringLiteral("done");

    llm::MessageBlock thinking;
    thinking.type = QStringLiteral("thinking");
    thinking.text = QStringLiteral("思路");
    thinking.signature = QStringLiteral("th_sig");
    a1.blocks.append(thinking);

    llm::MessageBlock t1;
    t1.type = QStringLiteral("text");
    t1.text = QStringLiteral("答案A");
    llm::Citation cite;
    cite.type = QStringLiteral("web_search_result_location");
    cite.url = QStringLiteral("https://cite.example");
    cite.title = QStringLiteral("引用");
    t1.citations.append(cite);
    a1.blocks.append(t1);

    llm::MessageBlock t2;
    t2.type = QStringLiteral("text");
    t2.text = QStringLiteral("答案B");
    a1.blocks.append(t2);

    llm::MessageBlock search_use;
    search_use.type = QStringLiteral("server_tool_use");
    search_use.id = QStringLiteral("s1");
    search_use.name = QStringLiteral("deepseek_web_search");
    search_use.kind = QStringLiteral("search");
    search_use.input = QJsonObject{{QStringLiteral("query"), QStringLiteral("x")}};
    a1.blocks.append(search_use);

    llm::MessageBlock search_res;
    search_res.type = QStringLiteral("web_search_tool_result");
    search_res.toolUseId = QStringLiteral("s1");
    llm::SearchResult sr;
    sr.title = QStringLiteral("结果");
    sr.url = QStringLiteral("https://r.example");
    search_res.results.append(sr);
    a1.blocks.append(search_res);

    llm::MessageBlock t3;
    t3.type = QStringLiteral("text");
    t3.text = QStringLiteral("补充");
    a1.blocks.append(t3);

    llm::MessageBlock read_use;
    read_use.type = QStringLiteral("server_tool_use");
    read_use.id = QStringLiteral("r1");
    read_use.name = QStringLiteral("deepseek_read_url");
    read_use.kind = QStringLiteral("read_link");
    read_use.input = QJsonObject{{QStringLiteral("url"), QStringLiteral("https://e.com")}};
    a1.blocks.append(read_use);

    llm::MessageBlock read_res;
    read_res.type = QStringLiteral("web_fetch_tool_result");
    read_res.toolUseId = QStringLiteral("r1");
    read_res.fetch.url = QStringLiteral("https://e.com");
    read_res.fetch.title = QStringLiteral("E");
    read_res.fetch.text = QStringLiteral("正文");
    read_res.resultSignature = QStringLiteral("fetch_sig");
    a1.blocks.append(read_res);

    llm::MessageBlock read_bad_use;
    read_bad_use.type = QStringLiteral("server_tool_use");
    read_bad_use.id = QStringLiteral("r2");
    read_bad_use.name = QStringLiteral("deepseek_read_url");
    read_bad_use.kind = QStringLiteral("read_link");
    read_bad_use.input = QJsonObject{{QStringLiteral("url"), QStringLiteral("https://nosig.com")}};
    a1.blocks.append(read_bad_use);

    llm::MessageBlock read_bad_res;
    read_bad_res.type = QStringLiteral("web_fetch_tool_result");
    read_bad_res.toolUseId = QStringLiteral("r2");
    read_bad_res.fetch.url = QStringLiteral("https://nosig.com");
    a1.blocks.append(read_bad_res);
    history.append(a1);

    llm::Message u2;
    u2.role = QStringLiteral("user");
    u2.text = QStringLiteral("第二问");
    history.append(u2);
    llm::Message a2;
    a2.role = QStringLiteral("assistant");
    a2.status = QStringLiteral("done");
    llm::MessageBlock t4;
    t4.type = QStringLiteral("text");
    t4.text = QStringLiteral("第二答");
    a2.blocks.append(t4);
    history.append(a2);

    // 拒绝与报错的轮次不回放
    llm::Message u3;
    u3.role = QStringLiteral("user");
    u3.text = QStringLiteral("拒绝");
    history.append(u3);
    llm::Message a3;
    a3.role = QStringLiteral("assistant");
    a3.status = QStringLiteral("refusal");
    a3.stopReason = QStringLiteral("refusal");
    history.append(a3);

    llm::Message u4;
    u4.role = QStringLiteral("user");
    u4.text = QStringLiteral("错误");
    history.append(u4);
    llm::Message a4;
    a4.role = QStringLiteral("assistant");
    a4.status = QStringLiteral("error");
    history.append(a4);

    // 无文字且附件没有 serverId 的历史提问跳过
    llm::Message u5;
    u5.role = QStringLiteral("user");
    u5.attachments.append(make_attachment(QStringLiteral("a5"), QStringLiteral("old.txt"), false, QString()));
    history.append(u5);
    llm::Message a5;
    a5.role = QStringLiteral("assistant");
    a5.status = QStringLiteral("done");
    a5.blocks.append(t4);
    history.append(a5);

    llm::Message current;
    current.role = QStringLiteral("user");
    current.text = QStringLiteral("现在");
    current.attachments.append(make_attachment(QStringLiteral("a1"), QStringLiteral("pic.png"), true,
                                               QStringLiteral("file_img")));
    current.attachments.append(make_attachment(QStringLiteral("a2"), QStringLiteral("doc.txt"), false,
                                               QStringLiteral("file_doc")));
    current.attachments.append(make_attachment(QStringLiteral("a3"), QStringLiteral("noserver.txt"), false,
                                               QString()));

    const QJsonArray messages = DeepSeekAdapter::build_messages(history, current, QDate(2026, 12, 23));
    QCOMPARE(messages.size(), 6);

    QCOMPARE(messages[0].toObject().value(QStringLiteral("role")).toString(), QStringLiteral("latest_reminder"));
    const QString reminder = messages[0].toObject().value(QStringLiteral("content")).toString();
    QVERIFY(reminder.contains(QStringLiteral("2026年12月23日")));
    QVERIFY(reminder.contains(QStringLiteral("星期三")));
    QVERIFY(reminder.contains(QStringLiteral("Web")));

    QCOMPARE(messages[1].toObject().value(QStringLiteral("role")).toString(), QStringLiteral("user"));
    QCOMPARE(messages[1].toObject().value(QStringLiteral("content")).toString(), QStringLiteral("第一问"));

    QCOMPARE(messages[2].toObject().value(QStringLiteral("role")).toString(), QStringLiteral("assistant"));
    const QJsonArray ac = messages[2].toObject().value(QStringLiteral("content")).toArray();
    QCOMPARE(ac.size(), 3);
    QCOMPARE(ac[0].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(ac[0].toObject().value(QStringLiteral("text")).toString(), QStringLiteral("答案A答案B\n\n补充"));
    QCOMPARE(ac[1].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("server_tool_use"));
    QCOMPARE(ac[1].toObject().value(QStringLiteral("id")).toString(), QStringLiteral("r1"));
    QCOMPARE(ac[2].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("web_fetch_tool_result"));
    const QJsonObject fetch_content = ac[2].toObject().value(QStringLiteral("content")).toObject();
    QCOMPARE(fetch_content.value(QStringLiteral("type")).toString(), QStringLiteral("web_fetch_result"));
    QCOMPARE(fetch_content.value(QStringLiteral("signature")).toString(), QStringLiteral("fetch_sig"));

    const QString ac_dump = QString::fromUtf8(QJsonDocument(ac).toJson(QJsonDocument::Compact));
    QVERIFY(!ac_dump.contains(QStringLiteral("th_sig")));
    QVERIFY(!ac_dump.contains(QStringLiteral("deepseek_web_search")));
    QVERIFY(!ac_dump.contains(QStringLiteral("nosig.com")));

    // 第二问（同一天，不重复插入 latest_reminder）
    QCOMPARE(messages[3].toObject().value(QStringLiteral("content")).toString(), QStringLiteral("第二问"));
    QCOMPARE(messages[4].toObject().value(QStringLiteral("content")).toArray().first().toObject()
                 .value(QStringLiteral("text")).toString(),
             QStringLiteral("第二答"));

    // 当前提问：文件块在前，文本块在后，无 serverId 的附件忽略
    const QJsonObject cur = messages[5].toObject();
    const QJsonArray cur_content = cur.value(QStringLiteral("content")).toArray();
    QCOMPARE(cur_content.size(), 3);
    QCOMPARE(cur_content[0].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("image"));
    QCOMPARE(cur_content[0].toObject().value(QStringLiteral("source")).toObject()
                 .value(QStringLiteral("file_id")).toString(),
             QStringLiteral("file_img"));
    QCOMPARE(cur_content[1].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("document"));
    QCOMPARE(cur_content[1].toObject().value(QStringLiteral("source")).toObject()
                 .value(QStringLiteral("file_id")).toString(),
             QStringLiteral("file_doc"));
    QCOMPARE(cur_content[2].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(cur_content[2].toObject().value(QStringLiteral("text")).toString(), QStringLiteral("现在"));
}

/**
 * @brief       测试附件块、beta 请求头与请求头字段
 *
 * @return      none
 * @doxygen_sig_fp deb59c85a22d079c
 */
void RequestSerializationTest::attachments_and_beta_header()
{
    llm::Message current;
    current.role = QStringLiteral("user");
    current.text = QStringLiteral("看图");
    current.attachments.append(make_attachment(QStringLiteral("a1"), QStringLiteral("pic.png"), true,
                                               QStringLiteral("file_1")));
    const QJsonArray messages = DeepSeekAdapter::build_messages({}, current, QDate(2026, 12, 23));
    QVERIFY(DeepSeekAdapter::has_file_blocks(messages));

    llm::ChatRequest req;
    req.apiKey = QStringLiteral("sk-test");
    req.messages = messages;
    req.thinking = true;
    req.searchEnabled = false;
    req.titleEnabled = false;
    req.maxTokens = 0;
    const QJsonObject body = DeepSeekAdapter::build_request_body(req);
    QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("deepseek-flash"));
    QCOMPARE(body.value(QStringLiteral("system")).toString(), DeepSeekAdapter::default_system_prompt());
    QCOMPARE(body.value(QStringLiteral("thinking")).toObject().value(QStringLiteral("type")).toString(),
             QStringLiteral("enabled"));
    QCOMPARE(body.value(QStringLiteral("safety_check")).toObject().value(QStringLiteral("level")).toString(),
             QStringLiteral("high"));
    QVERIFY(body.value(QStringLiteral("stream")).toBool());
    QVERIFY(!body.contains(QStringLiteral("max_tokens")));
    QVERIFY(!body.contains(QStringLiteral("title")));
    const QJsonArray tools = body.value(QStringLiteral("tools")).toArray();
    QCOMPARE(tools.size(), 1);
    QCOMPARE(tools.first().toObject().value(QStringLiteral("name")).toString(),
             QStringLiteral("deepseek_read_url"));

    const QNetworkRequest r_beta = DeepSeekAdapter::make_api_request(
        QStringLiteral("https://api.deepseek.com/anthropic/v1/messages"), QStringLiteral("sk"), true, true);
    QCOMPARE(r_beta.rawHeader("anthropic-beta"), QByteArray("files-api-2025-04-14"));
    QCOMPARE(r_beta.rawHeader("x-api-key"), QByteArray("sk"));
    QCOMPARE(r_beta.rawHeader("anthropic-version"), QByteArray("2023-06-01"));
    QCOMPARE(r_beta.rawHeader("accept"), QByteArray("text/event-stream"));
    QCOMPARE(r_beta.attribute(QNetworkRequest::RedirectPolicyAttribute).toInt(),
             static_cast<int>(QNetworkRequest::ManualRedirectPolicy));

    const QNetworkRequest r_plain = DeepSeekAdapter::make_api_request(
        QStringLiteral("https://api.deepseek.com/anthropic/v1/messages"), QStringLiteral("sk"), false, true);
    QVERIFY(r_plain.rawHeader("anthropic-beta").isEmpty());
}

/**
 * @brief       测试请求体模型、思考、搜索与标题开关
 *
 * @return      none
 * @doxygen_sig_fp 0acd5b1c45ad3e73
 */
void RequestSerializationTest::request_body_switches()
{
    llm::ChatRequest req;
    req.searchEnabled = true;
    req.titleEnabled = true;
    req.thinking = false;
    req.maxTokens = 256000;
    req.model = QStringLiteral("deepseek-v4-pro");
    const QJsonObject body = DeepSeekAdapter::build_request_body(req);
    QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("deepseek-v4-pro"));
    QCOMPARE(body.value(QStringLiteral("thinking")).toObject().value(QStringLiteral("type")).toString(),
             QStringLiteral("disabled"));
    QCOMPARE(body.value(QStringLiteral("max_tokens")).toInt(), 256000);
    QVERIFY(body.value(QStringLiteral("title")).toObject().value(QStringLiteral("enabled")).toBool());
    const QJsonArray tools = body.value(QStringLiteral("tools")).toArray();
    QCOMPARE(tools.size(), 2);
    QCOMPARE(tools[1].toObject().value(QStringLiteral("name")).toString(),
             QStringLiteral("deepseek_web_search"));
    QCOMPARE(DeepSeekAdapter::normalize_base_url(QStringLiteral("https://api.deepseek.com///")),
             QStringLiteral("https://api.deepseek.com"));
}

/**
 * @brief       运行请求序列化测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 7a6e601f09663b69
 */
int run_request_serialization_tests(int argc, char **argv)
{
    RequestSerializationTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "request_serialization_test.moc"
