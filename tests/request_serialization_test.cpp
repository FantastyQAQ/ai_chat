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

#include "model_provider.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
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
    /**
     * @brief       测试历史 latest_reminder 快照回放与跨天去重
     *
     * @return      none
     * @doxygen_sig_fp 8b5c6af6e43675e4
     */
    void latest_reminder_snapshot_per_round();
    /**
     * @brief       测试附件 file_id 失效文案的精确错误分类
     *
     * @return      none
     * @doxygen_sig_fp f20c72e9c88d6f52
     */
    void http_error_file_classification_precise();
    /**
     * @brief       测试流内错误对象的错误码分类
     *
     * @return      none
     * @doxygen_sig_fp 6bcf0b8fb7ba955d
     */
    void sse_error_object_classification();
    /**
     * @brief       测试 deepseek-v4-pro 自动省略工具、标题与 latest_reminder 扩展字段
     *
     * @return      none
     * @doxygen_sig_fp 37f817641caaa261
     */
    void deepseek_v4_pro_omits_unsupported_extensions();
    /**
     * @brief       测试非 DeepSeek 协议把图片附件以 base64 内容块内联发送
     *
     * @return      none
     * @doxygen_sig_fp 6e9e4630cc093bd1
     */
    void plain_messages_inline_images();
};

/**
 * @brief       测试非 DeepSeek 协议把图片附件以 base64 内容块内联发送
 *
 * 参考 deepseek-harness pi-ai：openai-completions 生成 image_url data URI，
 * anthropic-messages 生成 base64 image source；文本与图片共用一个用户消息内容块数组。
 *
 * @return      none
 * @doxygen_sig_fp 191557fdf7a552d4
 */
void RequestSerializationTest::plain_messages_inline_images()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString image_path = QDir(dir.path()).filePath(QStringLiteral("pic.png"));
    QImage image(4, 4, QImage::Format_RGB32);
    image.fill(QColor(255, 0, 0));
    QVERIFY(image.save(image_path, "PNG"));
    QFile image_file(image_path);
    QVERIFY(image_file.open(QIODevice::ReadOnly));
    const QByteArray image_bytes = image_file.readAll();
    image_file.close();

    llm::MessageAttachment img;
    img.id = QStringLiteral("img1");
    img.name = QStringLiteral("pic.png");
    img.isImage = true;
    img.mime = QStringLiteral("image/png");
    img.localPath = image_path;
    img.uploadState = QStringLiteral("ready");

    llm::Message current;
    current.role = QStringLiteral("user");
    current.text = QStringLiteral("看图");
    current.attachments.append(img);

    // openai-completions：image_url data URI + 文本块
    const QJsonArray openai_messages = DeepSeekAdapter::build_plain_messages(
        {}, current, QString::fromLatin1(protocol::kOpenAiCompletions));
    QCOMPARE(openai_messages.size(), 1);
    const QJsonObject openai_user = openai_messages.at(0).toObject();
    QCOMPARE(openai_user.value(QStringLiteral("role")).toString(), QStringLiteral("user"));
    const QJsonArray openai_blocks = openai_user.value(QStringLiteral("content")).toArray();
    QCOMPARE(openai_blocks.size(), 2);
    const QJsonObject openai_image = openai_blocks.at(0).toObject();
    QCOMPARE(openai_image.value(QStringLiteral("type")).toString(), QStringLiteral("image_url"));
    const QString data_url = openai_image.value(QStringLiteral("image_url")).toObject()
                                 .value(QStringLiteral("url")).toString();
    const QString prefix = QStringLiteral("data:image/png;base64,");
    QVERIFY(data_url.startsWith(prefix));
    QCOMPARE(QByteArray::fromBase64(data_url.mid(prefix.size()).toLatin1()), image_bytes);
    QCOMPARE(openai_blocks.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(openai_blocks.at(1).toObject().value(QStringLiteral("text")).toString(), QStringLiteral("看图"));

    // anthropic-messages：base64 image source + 文本块
    const QJsonArray anthropic_messages = DeepSeekAdapter::build_plain_messages(
        {}, current, QString::fromLatin1(protocol::kAnthropicMessages));
    const QJsonArray anthropic_blocks = anthropic_messages.at(0).toObject()
                                            .value(QStringLiteral("content")).toArray();
    QCOMPARE(anthropic_blocks.size(), 2);
    const QJsonObject anthropic_image = anthropic_blocks.at(0).toObject();
    QCOMPARE(anthropic_image.value(QStringLiteral("type")).toString(), QStringLiteral("image"));
    const QJsonObject source = anthropic_image.value(QStringLiteral("source")).toObject();
    QCOMPARE(source.value(QStringLiteral("type")).toString(), QStringLiteral("base64"));
    QCOMPARE(source.value(QStringLiteral("media_type")).toString(), QStringLiteral("image/png"));
    QCOMPARE(QByteArray::fromBase64(source.value(QStringLiteral("data")).toString().toLatin1()), image_bytes);
    QCOMPARE(anthropic_blocks.at(1).toObject().value(QStringLiteral("text")).toString(), QStringLiteral("看图"));
    // 内联 base64 图片块不应误判为需要 files-api beta 头的 DeepSeek 文件块
    QVERIFY(!DeepSeekAdapter::has_file_blocks(openai_messages));
    QVERIFY(!DeepSeekAdapter::has_file_blocks(anthropic_messages));

    // 非图片附件不进入内联消息；无图片时仍回退为纯文本字符串
    llm::Message doc_only;
    doc_only.role = QStringLiteral("user");
    doc_only.text = QStringLiteral("看文档");
    llm::MessageAttachment doc;
    doc.id = QStringLiteral("doc1");
    doc.name = QStringLiteral("doc.txt");
    doc.isImage = false;
    doc.localPath = image_path;
    doc_only.attachments.append(doc);
    const QJsonArray doc_messages = DeepSeekAdapter::build_plain_messages(
        {}, doc_only, QString::fromLatin1(protocol::kOpenAiCompletions));
    QCOMPARE(doc_messages.at(0).toObject().value(QStringLiteral("content")).toString(), QStringLiteral("看文档"));

    // 历史中带图片的提问同样回放，助手回复保持纯文本
    llm::Message answer;
    answer.role = QStringLiteral("assistant");
    answer.status = QStringLiteral("done");
    llm::MessageBlock text_block;
    text_block.type = QStringLiteral("text");
    text_block.text = QStringLiteral("看到了");
    answer.blocks.append(text_block);
    llm::Message followup;
    followup.role = QStringLiteral("user");
    followup.text = QStringLiteral("继续");
    const QJsonArray replayed = DeepSeekAdapter::build_plain_messages(
        {current, answer}, followup, QString::fromLatin1(protocol::kOpenAiCompletions));
    QCOMPARE(replayed.size(), 3);
    QCOMPARE(replayed.at(0).toObject().value(QStringLiteral("content")).toArray().size(), 2);
    QCOMPARE(replayed.at(1).toObject().value(QStringLiteral("content")).toString(), QStringLiteral("看到了"));
    QCOMPARE(replayed.at(2).toObject().value(QStringLiteral("content")).toString(), QStringLiteral("继续"));

    // 超宽图片按 pi-ai 默认策略缩放到 2000px 内并重编码为 JPEG 内联
    const QString wide_path = QDir(dir.path()).filePath(QStringLiteral("wide.png"));
    QImage wide(2200, 10, QImage::Format_RGB32);
    wide.fill(QColor(0, 128, 255));
    QVERIFY(wide.save(wide_path, "PNG"));
    llm::Message wide_msg;
    wide_msg.role = QStringLiteral("user");
    llm::MessageAttachment wide_att = img;
    wide_att.localPath = wide_path;
    wide_msg.attachments.append(wide_att);
    const QJsonArray wide_messages = DeepSeekAdapter::build_plain_messages(
        {}, wide_msg, QString::fromLatin1(protocol::kOpenAiCompletions));
    const QJsonArray wide_blocks = wide_messages.at(0).toObject().value(QStringLiteral("content")).toArray();
    const QString wide_url = wide_blocks.at(0).toObject().value(QStringLiteral("image_url")).toObject()
                                 .value(QStringLiteral("url")).toString();
    const QString jpeg_prefix = QStringLiteral("data:image/jpeg;base64,");
    QVERIFY(wide_url.startsWith(jpeg_prefix));
    const QByteArray wide_bytes = QByteArray::fromBase64(wide_url.mid(jpeg_prefix.size()).toLatin1());
    const QImage decoded = QImage::fromData(wide_bytes);
    QVERIFY(!decoded.isNull());
    QVERIFY(decoded.width() <= 2000);
    QVERIFY(decoded.width() > 1000);
}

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
    a1.latestReminder = QStringLiteral("2026-12-23,星期三,,Web,中文");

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
    a2.latestReminder = QStringLiteral("2026-12-23,星期三,,Web,中文");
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
    QVERIFY(reminder == QStringLiteral("2026-12-23,星期三,,Web,中文"));
    QCOMPARE(reminder.split(QLatin1Char(','), Qt::KeepEmptyParts).size(), 5);

    QCOMPARE(messages[1].toObject().value(QStringLiteral("role")).toString(), QStringLiteral("user"));
    QCOMPARE(messages[1].toObject().value(QStringLiteral("content")).toString(), QStringLiteral("第一问"));

    QCOMPARE(messages[2].toObject().value(QStringLiteral("role")).toString(), QStringLiteral("assistant"));
    const QJsonArray ac = messages[2].toObject().value(QStringLiteral("content")).toArray();
    QCOMPARE(ac.size(), 3);
    QCOMPARE(ac[0].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QCOMPARE(ac[0].toObject().value(QStringLiteral("text")).toString(), QStringLiteral("答案A答案B\n\n补充"));
    QCOMPARE(ac[1].toObject().value(QStringLiteral("type")).toString(), QStringLiteral("server_tool_use"));
    QCOMPARE(ac[1].toObject().value(QStringLiteral("id")).toString(), QStringLiteral("r1"));
    const QJsonObject content = ac[2].toObject();
    QCOMPARE(content.value(QStringLiteral("type")).toString(), QStringLiteral("web_fetch_tool_result"));
    QCOMPARE(content.value(QStringLiteral("kind")).toString(), QStringLiteral("read_link"));
    QCOMPARE(content.value(QStringLiteral("tool_use_id")).toString(), QStringLiteral("r1"));
    // signature 位于结果块顶层，不放入 web_fetch_result 内层
    QCOMPARE(content.value(QStringLiteral("signature")).toString(), QStringLiteral("fetch_sig"));
    const QJsonObject fetch_content = content.value(QStringLiteral("content")).toObject();
    QCOMPARE(fetch_content.value(QStringLiteral("type")).toString(), QStringLiteral("web_fetch_result"));
    QVERIFY(!fetch_content.contains(QStringLiteral("signature")));
    const QJsonObject document = fetch_content.value(QStringLiteral("content")).toObject();
    QCOMPARE(document.value(QStringLiteral("type")).toString(), QStringLiteral("document"));
    QCOMPARE(document.value(QStringLiteral("source")).toObject().value(QStringLiteral("data")).toString(),
             QStringLiteral("正文"));
    QCOMPARE(document.value(QStringLiteral("title")).toString(), QStringLiteral("E"));
    QVERIFY(fetch_content.value(QStringLiteral("published_at")).isNull());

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
    req.model = QStringLiteral("deepseek-flash");
    const QJsonObject body = DeepSeekAdapter::build_request_body(req);
    QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("deepseek-flash"));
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
 * @brief       测试历史 latest_reminder 快照在各轮 user 前按需插入
 *
 * @return      none
 * @doxygen_sig_fp b15db92cfe690941
 */
void RequestSerializationTest::latest_reminder_snapshot_per_round()
{
    const QString r_dec26 = QStringLiteral("2026-12-26,星期六,,Web,中文");
    const QString r_dec27 = QStringLiteral("2026-12-27,星期日,,Web,中文");

    auto make_pair = [](const QString &q, const QString &a, const QString &reminder) {
        QVector<llm::Message> pair;
        llm::Message u;
        u.role = QStringLiteral("user");
        u.text = q;
        pair.append(u);
        llm::Message ans;
        ans.role = QStringLiteral("assistant");
        ans.status = QStringLiteral("done");
        llm::MessageBlock tb;
        tb.type = QStringLiteral("text");
        tb.text = a;
        ans.blocks.append(tb);
        ans.latestReminder = reminder;
        pair.append(ans);
        return pair;
    };

    QVector<llm::Message> history = make_pair(QStringLiteral("q1"), QStringLiteral("a1"), r_dec26)
        + make_pair(QStringLiteral("q2"), QStringLiteral("a2"), r_dec27)
        + make_pair(QStringLiteral("q3"), QStringLiteral("a3"), r_dec27);
    llm::Message current;
    current.role = QStringLiteral("user");
    current.text = QStringLiteral("q4");

    // q2/q3 的 12月27日 快照相邻相同只插一次；当前问题无快照用传入日期兜底（同日再次去重不插）
    QJsonArray out = DeepSeekAdapter::build_messages(history, current, QDate(2026, 12, 27));
    QStringList roles;
    for (const QJsonValue &v : out)
        roles.append(v.toObject().value(QStringLiteral("role")).toString());
    QCOMPARE(roles, QStringList({QStringLiteral("latest_reminder"), QStringLiteral("user"),
                                 QStringLiteral("assistant"), QStringLiteral("latest_reminder"),
                                 QStringLiteral("user"), QStringLiteral("assistant"),
                                 QStringLiteral("user"), QStringLiteral("assistant"),
                                 QStringLiteral("user")}));
    QCOMPARE(out.at(0).toObject().value(QStringLiteral("content")).toString(), r_dec26);
    QCOMPARE(out.at(3).toObject().value(QStringLiteral("content")).toString(), r_dec27);

    // 历史快照与当前兜底日期不同（跨到 12月28日）时，当前 user 前再插一次兜底 reminder
    out = DeepSeekAdapter::build_messages(history, current, QDate(2026, 12, 28));
    QCOMPARE(out.size(), 10);
    QCOMPARE(out.at(8).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("latest_reminder"));
    QVERIFY(out.at(8).toObject().value(QStringLiteral("content")).toString().contains(QStringLiteral("2026-12-28")));
    QCOMPARE(out.at(9).toObject().value(QStringLiteral("content")).toString(), QStringLiteral("q4"));

    // 旧版落盘的四段快照归一为合法五段并保留原日期，不被替换成今天的日期
    QVector<llm::Message> legacy_history = history;
    legacy_history[0].latestReminder = QStringLiteral("2026年12月26日,星期六,Web,简体中文");
    legacy_history[1].latestReminder = QStringLiteral("2026年12月26日,星期六,Web,简体中文");
    out = DeepSeekAdapter::build_messages(legacy_history, current, QDate(2026, 12, 28));
    QCOMPARE(out.size(), 10);
    QCOMPARE(out.at(0).toObject().value(QStringLiteral("content")).toString(), r_dec26);
    QCOMPARE(out.at(3).toObject().value(QStringLiteral("content")).toString(), r_dec27);
    QCOMPARE(out.at(8).toObject().value(QStringLiteral("content")).toString(),
             QStringLiteral("2026-12-28,星期一,,Web,中文"));

    // 缺少快照的历史轮（如 ZIP 导入）不插入 reminder，与 chat-demo 一致；当前提问仍带本轮兜底
    QVector<llm::Message> no_snapshot = make_pair(QStringLiteral("q1"), QStringLiteral("a1"), QString());
    out = DeepSeekAdapter::build_messages(no_snapshot, current, QDate(2026, 12, 28));
    QCOMPARE(out.size(), 4);
    QCOMPARE(out.at(0).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("user"));
    QCOMPARE(out.at(1).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("assistant"));
    QCOMPARE(out.at(2).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("latest_reminder"));
    QCOMPARE(out.at(2).toObject().value(QStringLiteral("content")).toString(),
             QStringLiteral("2026-12-28,星期一,,Web,中文"));
    QCOMPARE(out.at(3).toObject().value(QStringLiteral("role")).toString(), QStringLiteral("user"));
}

/**
 * @brief       测试 deepseek-v4-pro 自动省略不支持扩展并保留文档附件
 *
 * @return      none
 * @doxygen_sig_fp 498a991d898196d3
 */
void RequestSerializationTest::deepseek_v4_pro_omits_unsupported_extensions()
{
    llm::Message u;
    u.role = QStringLiteral("user");
    u.text = QStringLiteral("你好");
    llm::ChatRequest req;
    req.model = QStringLiteral("deepseek-v4-pro");
    req.thinking = true;
    req.searchEnabled = true;
    req.titleEnabled = true;
    req.messages = DeepSeekAdapter::build_messages({}, u, QDate(2026, 12, 28));

    const QJsonObject body = DeepSeekAdapter::build_request_body(req);
    QCOMPARE(body.value(QStringLiteral("model")).toString(), QStringLiteral("deepseek-v4-pro"));
    QVERIFY(!body.contains(QStringLiteral("tools")));
    QVERIFY(!body.contains(QStringLiteral("title")));
    QVERIFY(body.contains(QStringLiteral("thinking")));
    QVERIFY(body.contains(QStringLiteral("safety_check")));

    const QJsonArray out = body.value(QStringLiteral("messages")).toArray();
    for (const QJsonValue &v : out)
        QVERIFY(v.toObject().value(QStringLiteral("role")).toString() != QLatin1String("latest_reminder"));

    // deepseek-flash 默认仍带完整扩展
    req.model = QStringLiteral("deepseek-flash");
    const QJsonObject flash_body = DeepSeekAdapter::build_request_body(req);
    QVERIFY(flash_body.contains(QStringLiteral("tools")));
    QVERIFY(flash_body.contains(QStringLiteral("title")));
    QVERIFY(DeepSeekAdapter::supports_deepseek_extensions(req.model));

    // v4-pro 基础消息：保留 document 文件块，跳过图片附件，助手仅回传纯文本
    llm::Message with_doc;
    with_doc.role = QStringLiteral("user");
    with_doc.text = QStringLiteral("看下这份文档");
    llm::MessageAttachment doc;
    doc.id = QStringLiteral("a1");
    doc.isImage = false;
    doc.serverId = QStringLiteral("file-api-doc");
    llm::MessageAttachment img;
    img.id = QStringLiteral("a2");
    img.isImage = true;
    img.serverId = QStringLiteral("file-api-img");
    with_doc.attachments = {doc, img};

    const QJsonArray basic = DeepSeekAdapter::build_basic_messages({}, with_doc);
    QCOMPARE(basic.size(), 1);
    const QJsonArray content = basic.first().toObject().value(QStringLiteral("content")).toArray();
    QCOMPARE(content.size(), 2);
    QCOMPARE(content.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("document"));
    QCOMPARE(content.at(0).toObject().value(QStringLiteral("source")).toObject()
                 .value(QStringLiteral("file_id")).toString(),
             QStringLiteral("file-api-doc"));
    QCOMPARE(content.at(1).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("text"));
    QVERIFY(DeepSeekAdapter::has_file_blocks(basic));

    // build_request_body 双保险：即便传入带 latest_reminder 与 image 块的消息也会被剔除
    llm::ChatRequest raw_req;
    raw_req.model = QStringLiteral("deepseek-v4-pro");
    raw_req.messages = DeepSeekAdapter::build_messages({}, with_doc, QDate(2026, 12, 28));
    const QJsonObject raw_body = DeepSeekAdapter::build_request_body(raw_req);
    const QJsonArray raw_messages = raw_body.value(QStringLiteral("messages")).toArray();
    QCOMPARE(raw_messages.size(), 1);
    const QJsonArray raw_content = raw_messages.first().toObject().value(QStringLiteral("content")).toArray();
    QCOMPARE(raw_content.size(), 2);
    QCOMPARE(raw_content.at(0).toObject().value(QStringLiteral("type")).toString(), QStringLiteral("document"));
}

/**
 * @brief       测试 classify_http_error 的附件失效精确匹配与普通 400 不误判
 *
 * @return      none
 * @doxygen_sig_fp 426fbca0e6047cbf
 */
void RequestSerializationTest::http_error_file_classification_precise()
{
    using llm::LlmErrorCode;
    const auto body_with_msg = [](const QByteArray &msg) {
        return QByteArray("{\"error\":{\"type\":\"invalid_request_error\",\"message\":\"") + msg + "\"}}";
    };

    const llm::LlmError doc_err = llm::classify_http_error(
        400, body_with_msg("document source block is not supported in this field"), QStringLiteral("req-1"));
    QCOMPARE(doc_err.code, LlmErrorCode::InvalidRequest);
    QVERIFY(!doc_err.fileRelated);

    const QByteArray exact_msgs[] = {
        "file_ids do not exist or are not created under your account: file-api-1",
        "File data not found for file_id file-api-2",
        "messages.0.content.0.source.file_id: invalid file_id",
    };
    for (const QByteArray &m : exact_msgs) {
        const llm::LlmError e = llm::classify_http_error(400, body_with_msg(m));
        QCOMPARE(e.code, LlmErrorCode::FileError);
        QVERIFY(e.fileRelated);
    }

    // 非 400 状态即使文案相同也不判 FileError；413 仍判 InvalidRequest
    const llm::LlmError not_found = llm::classify_http_error(404, body_with_msg(exact_msgs[0]));
    QCOMPARE(not_found.code, LlmErrorCode::HttpError);
    QVERIFY(!not_found.fileRelated);
    const llm::LlmError too_large = llm::classify_http_error(413, body_with_msg("document too large"));
    QCOMPARE(too_large.code, LlmErrorCode::InvalidRequest);
    QVERIFY(!too_large.fileRelated);
}

/**
 * @brief       测试流内错误对象 parse_sse_error_object 类型映射
 *
 * @return      none
 * @doxygen_sig_fp 2385d5df16afc189
 */
void RequestSerializationTest::sse_error_object_classification()
{
    using llm::LlmErrorCode;
    const QJsonObject perm = QJsonDocument::fromJson(
        R"({"type":"error","error":{"type":"permission_error","message":"no permission"}})").object();
    const llm::LlmError auth_err = llm::parse_sse_error_object(perm);
    QCOMPARE(auth_err.code, LlmErrorCode::Auth);
    QVERIFY(!llm::is_retryable_code(auth_err.code));

    const QJsonObject invalid = QJsonDocument::fromJson(
        R"({"type":"error","error":{"type":"invalid_request_error","message":"bad param"}})").object();
    const llm::LlmError bad_req = llm::parse_sse_error_object(invalid);
    QCOMPARE(bad_req.code, LlmErrorCode::InvalidRequest);
    QVERIFY(!llm::is_retryable_code(bad_req.code));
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
