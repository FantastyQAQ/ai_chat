/**
 * @file        attachment_rules_test.cpp
 * @brief       附件规则单元测试（扩展名、purpose、大小限制与图片缩放）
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
#include "attachment_manager.h"

#include <QImage>
#include <QtTest/QtTest>

class AttachmentRulesTest : public QObject {
    Q_OBJECT
private slots:
    /**
     * @brief       测试附件扩展名白名单与图片判定
     *
     */
    void extensions();
    /**
     * @brief       测试附件 purpose 推断与大小/数量上限
     *
     * @return      none
     * @doxygen_sig_fp e5935b256e7ef60c
     */
    void purpose_and_limits();
    /**
     * @brief       测试附件校验在扩展名、大小与数量上的限制
     *
     * @return      none
     * @doxygen_sig_fp 576bcee2375ad241
     */
    void validation();
    /**
     * @brief       测试大图按长边 4096 等比缩放
     *
     * @return      none
     * @doxygen_sig_fp 1552d182e286ffdd
     */
    void image_scaling();
};

/**
 * @brief       测试附件扩展名白名单与图片判定
 *
 * @return      none
 * @doxygen_sig_fp c023b2548b38357b
 */
void AttachmentRulesTest::extensions()
{
    const QStringList exts = AttachmentManager::accepted_extensions();
    QVERIFY(exts.contains(QStringLiteral("png")));
    QVERIFY(exts.contains(QStringLiteral("pdf")));
    QVERIFY(exts.contains(QStringLiteral("docx")));
    QVERIFY(exts.contains(QStringLiteral("txt")));
    QVERIFY(exts.contains(QStringLiteral("epub")));
    QVERIFY(!exts.contains(QStringLiteral("heic")));
    QVERIFY(!exts.contains(QStringLiteral("heif")));
    QVERIFY(AttachmentManager::is_extension_allowed(QStringLiteral("a.PNG")));
    QVERIFY(AttachmentManager::is_extension_allowed(QStringLiteral("doc.pdf")));
    QVERIFY(!AttachmentManager::is_extension_allowed(QStringLiteral("virus.exe")));
    QVERIFY(!AttachmentManager::is_extension_allowed(QStringLiteral("noext")));
    QVERIFY(AttachmentManager::is_image_extension(QStringLiteral("x.jpg")));
    QVERIFY(!AttachmentManager::is_image_extension(QStringLiteral("x.pdf")));
}

/**
 * @brief       测试附件 purpose 推断与大小/数量上限
 *
 * @return      none
 * @doxygen_sig_fp 6e3e355281221395
 */
void AttachmentRulesTest::purpose_and_limits()
{
    QCOMPARE(AttachmentManager::purpose_for(QStringLiteral("a.png")), static_cast<int>(AttachmentManager::PurposeNone));
    QCOMPARE(AttachmentManager::purpose_for(QStringLiteral("a.pdf")), static_cast<int>(AttachmentManager::PurposeRichLayout));
    QCOMPARE(AttachmentManager::purpose_for(QStringLiteral("a.docx")), static_cast<int>(AttachmentManager::PurposeRichLayout));
    QCOMPARE(AttachmentManager::purpose_for(QStringLiteral("a.pptx")), static_cast<int>(AttachmentManager::PurposeRichLayout));
    QCOMPARE(AttachmentManager::purpose_for(QStringLiteral("a.txt")), static_cast<int>(AttachmentManager::PurposeUserData));
    QCOMPARE(AttachmentManager::purpose_for(QStringLiteral("a.xlsx")), static_cast<int>(AttachmentManager::PurposeUserData));

    const qint64 mb = 1024LL * 1024LL;
    QCOMPARE(AttachmentManager::max_file_size(QStringLiteral("a.txt")), 32LL * mb);
    QCOMPARE(AttachmentManager::max_file_size(QStringLiteral("a.pdf")), 64LL * mb);
    QCOMPARE(AttachmentManager::max_file_size(QStringLiteral("a.png")), 64LL * mb);
    QCOMPARE(AttachmentManager::max_attachment_count(), 50);
}

/**
 * @brief       测试附件校验在扩展名、大小与数量上的限制
 *
 * @return      none
 * @doxygen_sig_fp 04e27cf1ccc97871
 */
void AttachmentRulesTest::validation()
{
    const qint64 mb = 1024LL * 1024LL;
    QVERIFY(AttachmentManager::validate_attachment(QStringLiteral("a.txt"), 100, 0).isEmpty());
    QVERIFY(!AttachmentManager::validate_attachment(QStringLiteral("a.exe"), 100, 0).isEmpty());
    QVERIFY(!AttachmentManager::validate_attachment(QStringLiteral("a.txt"), 33 * mb, 0).isEmpty());
    QVERIFY(AttachmentManager::validate_attachment(QStringLiteral("a.pdf"), 33 * mb, 0).isEmpty());
    QVERIFY(!AttachmentManager::validate_attachment(QStringLiteral("a.png"), 65 * mb, 0).isEmpty());
    QVERIFY(AttachmentManager::validate_attachment(QStringLiteral("a.png"), 63 * mb, 0).isEmpty());
    QVERIFY(!AttachmentManager::validate_attachment(QStringLiteral("a.txt"), 100, 50).isEmpty());
    QVERIFY(!AttachmentManager::validate_attachment(QStringLiteral("a.txt"), 0, 0).isEmpty());
}

/**
 * @brief       测试大图按长边 4096 等比缩放
 *
 * @return      none
 * @doxygen_sig_fp 8b40a8cce812c343
 */
void AttachmentRulesTest::image_scaling()
{
    QImage huge(8192, 4096, QImage::Format_RGB32);
    huge.fill(Qt::white);
    bool scaled = false;
    const QImage out = AttachmentManager::scale_image_if_needed(huge, &scaled);
    QVERIFY(scaled);
    QCOMPARE(out.width(), 4096);
    QCOMPARE(out.height(), 2048);

    QImage small(100, 50, QImage::Format_RGB32);
    small.fill(Qt::white);
    bool scaled2 = true;
    const QImage out2 = AttachmentManager::scale_image_if_needed(small, &scaled2);
    QVERIFY(!scaled2);
    QCOMPARE(out2.width(), 100);
    QCOMPARE(out2.height(), 50);

    // 极细长图片：整数除法曾把短边算成 0 导致缩放失败，修复后短边至少为 1 且不产生空图
    QImage thin_tall(1, 20000, QImage::Format_RGB32);
    thin_tall.fill(Qt::white);
    const QImage tall_out = AttachmentManager::scale_image_if_needed(thin_tall);
    QVERIFY(!tall_out.isNull());
    QVERIFY(tall_out.width() >= 1);
    QVERIFY(tall_out.height() <= 4096);

    QImage thin_wide(20000, 1, QImage::Format_RGB32);
    thin_wide.fill(Qt::white);
    const QImage wide_out = AttachmentManager::scale_image_if_needed(thin_wide);
    QVERIFY(!wide_out.isNull());
    QVERIFY(wide_out.height() >= 1);
    QVERIFY(wide_out.width() <= 4096);
}

/**
 * @brief       运行附件规则测试套件
 *
 * @param[in]   {argc} int 命令行参数个数
 * @param[in]   {argv} char** 命令行参数数组
 * @return      测试执行状态码
 * @doxygen_sig_fp 29d5819111c3b02c
 */
int run_attachment_rules_tests(int argc, char **argv)
{
    AttachmentRulesTest tc;
    return QTest::qExec(&tc, argc, argv);
}

#include "attachment_rules_test.moc"
