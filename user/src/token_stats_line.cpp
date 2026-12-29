/**
 * @file        token_stats_line.cpp
 * @brief       输入框下方统计胶囊栏实现：会话统计、Token 用量与实时 Token 统计
 * @author      lch
 * @version     1.0
 * @date        20261229
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261229    <td>1.0       <td>lch       <td>创建（移植自 dsh-live-token-stats 与 deepseek-harness ui-chat 统计胶囊）
 * </table>
 */
#include "token_stats_line.h"

#include "theme.h"

#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>

namespace {

const int kPillIconSize = 14;

/**
 * @brief       千分位整数格式：517 / 1,234 / 12,300
 *
 * @param[in]   {n} double 数值
 * @return      格式化字符串
 * @doxygen_sig_fp 5617933e20d32282
 */
QString format_int(double n)
{
    if (!std::isfinite(n) || n < 0)
        return QStringLiteral("0");
    const QString raw = QString::number(qRound64(n));
    QString out;
    for (int i = 0; i < raw.size(); ++i) {
        if (i > 0 && (raw.size() - i) % 3 == 0)
            out += QLatin1Char(',');
        out += raw.at(i);
    }
    return out;
}

/**
 * @brief       紧凑 token 计数格式：517 / 12.2K / 517K / 1.2M
 *
 * @param[in]   {value} double 数值
 * @return      格式化字符串
 * @doxygen_sig_fp f6f044323590ec94
 */
QString format_tokens(double value)
{
    if (!std::isfinite(value) || value < 0)
        return QStringLiteral("0");
    auto scaled = [](double candidate) {
        if (candidate >= 100.0)
            return QString::number(qRound64(candidate));
        const double rounded = qRound(candidate * 10.0) / 10.0;
        QString s = QString::number(rounded, 'f', 1);
        if (s.endsWith(QLatin1String(".0")))
            s.chop(2);
        return s;
    };
    if (value < 1000.0)
        return QString::number(qRound64(value));
    if (value < 1000000.0)
        return scaled(value / 1000.0) + QStringLiteral("K");
    return scaled(value / 1000000.0) + QStringLiteral("M");
}

/**
 * @brief       精确整数 token 计数（千分位逗号）
 *
 * @param[in]   {value} qint64 数值
 * @return      格式化字符串
 * @doxygen_sig_fp db96ff773cc9311c
 */
QString format_exact_tokens(qint64 value)
{
    return format_int(static_cast<double>(qMax<qint64>(0, value)));
}

/**
 * @brief       固定一位小数的 TPS 格式（实时统计插件口径）
 *
 * @param[in]   {v} double 数值
 * @return      格式化字符串，非法值返回空
 * @doxygen_sig_fp 58ec86b346c17d25
 */
QString format_tps(double v)
{
    if (!std::isfinite(v) || v < 0)
        return QString();
    return QString::number(v, 'f', 1);
}

/**
 * @brief       紧凑 TPS 格式（harness 口径：>=10 取整，否则保留 1 位小数）
 *
 * @param[in]   {v} double 数值
 * @return      格式化字符串
 * @doxygen_sig_fp 7e3a3a354f31d050
 */
QString format_tps_compact(double v)
{
    if (!std::isfinite(v) || v < 0)
        return QStringLiteral("0");
    if (v >= 10.0)
        return QString::number(qRound64(v));
    const double rounded = qRound(v * 10.0) / 10.0;
    QString s = QString::number(rounded, 'f', 1);
    if (s.endsWith(QLatin1String(".0")))
        s.chop(2);
    return s;
}

/**
 * @brief       紧凑时长格式：45.0s；满分钟显示 2m42s（实时统计插件口径）
 *
 * @param[in]   {ms} qint64 毫秒数
 * @return      格式化字符串
 * @doxygen_sig_fp b3c7c3cd8b704711
 */
QString format_duration(qint64 ms)
{
    if (ms < 0)
        return QString();
    const double s = static_cast<double>(ms) / 1000.0;
    if (s < 60.0)
        return QString::number(s, 'f', 1) + QStringLiteral("s");
    const int whole = qRound(s);
    return QStringLiteral("%1m%2s").arg(whole / 60).arg(whole % 60);
}

/**
 * @brief       会话统计耗时格式：45.2秒 / 2分42秒（harness 中文口径）
 *
 * @param[in]   {ms} qint64 毫秒数
 * @return      格式化字符串
 * @doxygen_sig_fp 6fdaa17c4b53bcb6
 */
QString format_session_duration(qint64 ms)
{
    if (ms < 0)
        ms = 0;
    const double s = static_cast<double>(ms) / 1000.0;
    if (s < 60.0) {
        const double rounded = qRound(s * 10.0) / 10.0;
        QString num = QString::number(rounded, 'f', 1);
        if (num.endsWith(QLatin1String(".0")))
            num.chop(2);
        return num + QStringLiteral("秒");
    }
    const qint64 whole = qRound64(s);
    return QStringLiteral("%1分%2秒").arg(whole / 60).arg(whole % 60);
}

/**
 * @brief       估算相对实际的带符号百分比
 *
 * @param[in]   {estimated} double 估算值
 * @param[in]   {actual} double 实际值
 * @return      如 "+8%" / "±0%" / "-0%"
 * @doxygen_sig_fp d13e0db36b30dffa
 */
QString format_gap_pct(double estimated, double actual)
{
    if (!std::isfinite(estimated) || !std::isfinite(actual) || actual <= 0)
        return QString();
    const double pct = ((estimated - actual) / actual) * 100.0;
    const int rounded = qRound(pct);
    if (rounded == 0) {
        if (estimated == actual)
            return QStringLiteral("±0%");
        return pct >= 0 ? QStringLiteral("+0%") : QStringLiteral("-0%");
    }
    const QString sign = pct >= 0 ? QStringLiteral("+") : QString();
    return sign + QString::number(rounded) + QStringLiteral("%");
}

/**
 * @brief       缓存命中率（与 harness formatCacheHitPercent 一致，部分命中不四舍五入到 100%）
 *
 * @param[in]   {cache_read} qint64 缓存读取 token
 * @param[in]   {prompt_total} qint64 全部提示词输入 token
 * @return      百分比字符串，无输入时返回空
 * @doxygen_sig_fp fbddff19942c12fc
 */
QString format_cache_hit_percent(qint64 cache_read, qint64 prompt_total)
{
    if (prompt_total <= 0)
        return QString();
    const qint64 missed = prompt_total - cache_read;
    if (missed == 0)
        return QStringLiteral("100");
    // 0 位小数下的正半入百分比
    const qint64 units = (200 * cache_read + prompt_total) / (2 * prompt_total);
    if (units < 100)
        return QString::number(units);
    // 部分命中不得显示为 100%，按差距自动保留 99.9... 精度
    int places = 1;
    qint64 scaled_double_gap = missed * 200;
    const qint64 den_tens = prompt_total / 10;
    while (scaled_double_gap <= den_tens) {
        scaled_double_gap *= 10;
        ++places;
    }
    const qint64 den_ones = prompt_total % 10;
    int rounded_loss = 5;
    for (int loss = 1; loss < 5; ++loss) {
        const qint64 factor = loss * 2 + 1;
        const qint64 threshold = factor * den_tens + (factor * den_ones) / 10;
        if (scaled_double_gap <= threshold) {
            rounded_loss = loss;
            break;
        }
    }
    return QStringLiteral("99.") + QString(places - 1, QLatin1Char('9')) + QString::number(10 - rounded_loss);
}

/**
 * @brief       按指标名绘制对应线性图标（14px 网格）
 *
 * @param[in]   {label} const QString& 指标名
 * @return      图标
 * @doxygen_sig_fp cf0e493a2fc507c8
 */
QIcon make_stat_icon(const QString &label)
{
    const int scale = 2;
    QPixmap pix(kPillIconSize * scale, kPillIconSize * scale);
    pix.fill(Qt::transparent);
    pix.setDevicePixelRatio(scale);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing, true);
    // 位图已按 devicePixelRatio 放大，画笔直接使用 14px 逻辑坐标即可
    QPen pen(Theme::color(QStringLiteral("#8c959f")));
    pen.setWidthF(1.2);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);

    if (label.contains(QStringLiteral("估算"))) {
        p.drawLine(QPointF(2.5, 5.0), QPointF(11.5, 5.0));
        p.drawLine(QPointF(2.5, 5.0), QPointF(4.8, 2.8));
        p.drawLine(QPointF(11.5, 9.0), QPointF(2.5, 9.0));
        p.drawLine(QPointF(11.5, 9.0), QPointF(9.2, 11.2));
    } else if (label.contains(QStringLiteral("停顿"))) {
        p.drawRoundedRect(QRectF(4.2, 3.0, 1.6, 8.0), 0.6, 0.6);
        p.drawRoundedRect(QRectF(8.2, 3.0, 1.6, 8.0), 0.6, 0.6);
    } else if (label.contains(QStringLiteral("延迟"))) {
        p.drawEllipse(QPointF(7.0, 7.0), 5.0, 5.0);
        p.drawLine(QPointF(7.0, 4.2), QPointF(7.0, 7.0));
        p.drawLine(QPointF(7.0, 7.0), QPointF(9.2, 8.2));
    } else if (label.contains(QStringLiteral("token")) || label.contains(QStringLiteral("输出"))) {
        p.drawEllipse(QRectF(2.6, 2.4, 8.8, 3.2));
        p.drawLine(QPointF(2.6, 4.0), QPointF(2.6, 10.0));
        p.drawLine(QPointF(11.4, 4.0), QPointF(11.4, 10.0));
        p.drawArc(QRectF(2.6, 8.4, 8.8, 3.2), 180 * 16, 180 * 16);
        p.drawArc(QRectF(2.6, 5.4, 8.8, 3.2), 180 * 16, 180 * 16);
    } else {
        p.drawArc(QRectF(2.0, 2.6, 10.0, 10.0), 205 * 16, 130 * 16);
        p.drawLine(QPointF(7.0, 7.4), QPointF(10.0, 4.4));
        p.drawEllipse(QPointF(7.0, 7.4), 0.9, 0.9);
    }
    p.end();
    return QIcon(pix);
}

/// 详情面板顶层窗口（Popup，不透明背景，按 Esc 关闭）
class StatsPopup : public QFrame {
public:
    /**
     * @brief       构造详情面板（Popup，不透明背景，按 Esc 关闭）
     *
     * @param[in]   {parent} QWidget*= QWidget* 父对象
     * @return      none
     * @doxygen_sig_fp 7cdb6c65a0277721
     */
    explicit StatsPopup(QWidget *parent = nullptr)
        : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint)
    {
        setObjectName(QStringLiteral("statsPopup"));
        // 不启用透明窗口，改用不透明调色板 + 浅色边框，避免内容与下方输入框混在一起难以辨认
        setAutoFillBackground(true);
        QPalette pal = palette();
        pal.setColor(QPalette::Window, Theme::color(QStringLiteral("#ffffff")));
        setPalette(pal);
        setStyleSheet(QStringLiteral("QFrame#statsPopup{background:#ffffff;border:1px solid #d0d7de;}"));
    }
};

} // namespace

/**
 * @brief       构造统计状态带
 *
 * @param[in]   {parent} QWidget* 父对象
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp b247dfffada27324
 */
TokenStatsLine::TokenStatsLine(QWidget *parent)
    : QWidget(parent)
{
    QHBoxLayout *root = new QHBoxLayout(this);
    root->setContentsMargins(8, 4, 8, 0);
    root->setSpacing(2);
    root->addStretch(1);
    m_activity_pill = make_pill(QStringLiteral("activityStatsPill"));
    m_usage_pill = make_pill(QStringLiteral("usageStatsPill"));
    m_live_pill = make_pill(QStringLiteral("tokenStatsPill"));
    root->addWidget(m_activity_pill);
    root->addWidget(m_usage_pill);
    root->addWidget(m_live_pill);
    root->addStretch(1);
    connect(m_activity_pill, &QToolButton::clicked, this, [this]() {
        if (m_activity_view.detailed)
            open_panel(PanelKind::Activity, m_activity_pill);
    });
    connect(m_usage_pill, &QToolButton::clicked, this, [this]() {
        if (m_usage_view.detailed)
            open_panel(PanelKind::Usage, m_usage_pill);
    });
    connect(m_live_pill, &QToolButton::clicked, this, [this]() {
        if (m_live_view.detailed)
            open_panel(PanelKind::Live, m_live_pill);
    });

    m_popup = new StatsPopup(this);
    m_popup->installEventFilter(this);
    QVBoxLayout *pl = new QVBoxLayout(m_popup);
    pl->setContentsMargins(16, 16, 16, 16);
    pl->setSpacing(0);

    QHBoxLayout *title_row = new QHBoxLayout();
    title_row->setContentsMargins(0, 0, 0, 8);
    title_row->setSpacing(6);
    m_panel_icon = new QLabel(m_popup);
    m_panel_icon->setFixedSize(kPillIconSize, kPillIconSize);
    m_panel_icon->setStyleSheet(QStringLiteral("background:transparent;border:none;"));
    m_panel_title = new QLabel(m_popup);
    m_panel_title->setStyleSheet(
        QStringLiteral("color:#1f2328;font-size:13px;font-weight:600;background:transparent;border:none;"));
    m_panel_value = new QLabel(m_popup);
    m_panel_value->setStyleSheet(QStringLiteral("color:#57606a;font-size:12px;background:transparent;border:none;"));
    title_row->addWidget(m_panel_icon);
    title_row->addWidget(m_panel_title);
    title_row->addStretch(1);
    title_row->addWidget(m_panel_value);
    pl->addLayout(title_row);

    QFrame *rule = new QFrame(m_popup);
    rule->setFixedHeight(1);
    rule->setStyleSheet(QStringLiteral("background:#eaeef2;border:none;"));
    QVBoxLayout *rule_wrap = new QVBoxLayout();
    rule_wrap->setContentsMargins(0, 0, 0, 10);
    rule_wrap->addWidget(rule);
    pl->addLayout(rule_wrap);

    m_panel_grid = new QGridLayout();
    m_panel_grid->setContentsMargins(0, 0, 0, 0);
    m_panel_grid->setHorizontalSpacing(16);
    m_panel_grid->setVerticalSpacing(6);
    m_panel_grid->setColumnMinimumWidth(0, 76);
    pl->addLayout(m_panel_grid);

    connect(Theme::notifier(), &ThemeNotifier::changed, this, [this]() {
        apply_pill(m_activity_pill, m_activity_view);
        apply_pill(m_usage_pill, m_usage_view);
        apply_pill(m_live_pill, m_live_view);
        QPalette pal = m_popup->palette();
        pal.setColor(QPalette::Window, Theme::color(QStringLiteral("#ffffff")));
        m_popup->setPalette(pal);
        if (m_panel_kind != PanelKind::None)
            refresh_panel();
    });

    set_snapshot(LiveTokenStatsSnapshot());
}

/**
 * @brief       创建统计胶囊按钮
 *
 * @param[in]   {name} const QString& 对象名
 * @return      按钮控件
 * @doxygen_sig_fp 297e4501b5f37f02
 */
QToolButton *TokenStatsLine::make_pill(const QString &name)
{
    QToolButton *pill = new QToolButton(this);
    pill->setObjectName(name);
    pill->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    pill->setIconSize(QSize(kPillIconSize, kPillIconSize));
    pill->setCursor(Qt::PointingHandCursor);
    pill->setStyleSheet(QStringLiteral(
        "QToolButton{border:none;border-radius:11px;padding:1px 8px;color:#8c959f;font-size:12px;background:transparent;}"
        "QToolButton:hover{background:#f3f4f6;color:#57606a;}"));
    return pill;
}

/**
 * @brief       把视图应用到胶囊按钮
 *
 * @param[in]   {pill} QToolButton* 胶囊按钮
 * @param[in]   {view} const PillView& 胶囊视图
 * @return      none
 * @doxygen_sig_fp 2e966371320efc57
 */
void TokenStatsLine::apply_pill(QToolButton *pill, const PillView &view)
{
    pill->setVisible(view.visible);
    if (!view.visible)
        return;
    pill->setIcon(make_stat_icon(view.icon_label));
    QStringList values;
    for (const StatItem &item : view.summary)
        values.append(item.value);
    pill->setText(values.join(QStringLiteral(" · ")));
    pill->setToolTip(view.detailed ? QString() : pill->text());
    pill->setCursor(view.detailed ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

/**
 * @brief       生成实时 Token 统计胶囊视图
 *
 * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 快照
 * @return      胶囊视图
 * @doxygen_sig_fp e9b99a583af86d01
 */
TokenStatsLine::PillView TokenStatsLine::build_live_view(const LiveTokenStatsSnapshot &snapshot) const
{
    PillView view;
    const LiveTokenStatsSnapshot &s = snapshot;
    const bool generating = s.generating;
    const bool waiting = generating && !s.has_first_token;
    const TokenStatsSettled &last = s.last_settled;

    // 结算读数：上次步骤的准确/估算速度、估算与实际偏差，等待首字与空闲态共用
    auto settled_items = [&last]() {
        QVector<StatItem> out;
        if (!last.valid)
            return out;
        const qint64 dur_ms = last.end_ms - last.start_ms;
        if (dur_ms > 0) {
            const bool exact = last.has_actual;
            const bool has_tokens = exact || last.has_estimated;
            const double tokens = exact ? static_cast<double>(last.actual_tokens) : last.estimated_tokens;
            if (has_tokens) {
                out.append({exact ? QStringLiteral("准确速度") : QStringLiteral("估算速度"),
                            QString(exact ? QString() : QStringLiteral("~")) + format_tps(tokens / (dur_ms / 1000.0))
                                + QStringLiteral(" tok/s")});
            }
        }
        if (last.has_actual && last.has_estimated) {
            out.append({QStringLiteral("估算"),
                        QStringLiteral("%1 / 实际 %2 (%3)")
                            .arg(format_int(last.estimated_tokens), format_int(static_cast<double>(last.actual_tokens)),
                                 format_gap_pct(last.estimated_tokens, static_cast<double>(last.actual_tokens)))});
        } else if (last.has_estimated) {
            out.append({QStringLiteral("估算"), QStringLiteral("~") + format_int(last.estimated_tokens)
                                                  + QStringLiteral(" token")});
        }
        return out;
    };

    if (generating && s.has_first_token) {
        if (s.has_rate)
            view.items.append({QStringLiteral("实时速度"), QStringLiteral("~") + format_tps(s.rate) + QStringLiteral(" tok/s")});
        if (s.stall_ms > 0)
            view.items.append({QStringLiteral("已停顿"), format_duration(s.stall_ms)});
        view.items.append({QStringLiteral("实时输出"), QString(s.exact ? QString() : QStringLiteral("~"))
                                                          + format_int(s.output_tokens) + QStringLiteral(" token")});
        if (s.has_avg) {
            view.items.append({QStringLiteral("平均速度"), QString(s.exact ? QString() : QStringLiteral("~"))
                                                              + format_tps(s.avg_tps) + QStringLiteral(" tok/s")});
        }
        view.items.append({QStringLiteral("首字延迟"), format_duration(s.first_token_delay_ms)});
    } else if (waiting) {
        view.items += settled_items();
        view.items.append({QStringLiteral("首字延迟"), format_duration(s.elapsed_ms)});
    } else if (last.valid) {
        view.items += settled_items();
        if (last.has_first_token)
            view.items.append({QStringLiteral("首字延迟"), format_duration(last.first_token_ms - last.start_ms)});
    } else if (s.has_output && s.output_tokens > 0) {
        view.items.append({QStringLiteral("输出"), QString(s.exact ? QString() : QStringLiteral("~"))
                                                      + format_int(s.output_tokens) + QStringLiteral(" token")});
        if (s.has_first_token)
            view.items.append({QStringLiteral("首字延迟"), format_duration(s.first_token_delay_ms)});
    }
    view.detailed = !view.items.isEmpty();
    if (!view.detailed) {
        view.items = {{QStringLiteral("空闲"), QStringLiteral("发起对话后显示实时速度 / 输出 / 首字延迟")}};
        view.summary = view.items;
        view.icon_label = QStringLiteral("空闲");
        return view;
    }

    // 外显固定两个槽位：上格速度/停顿/首字延迟，下格输出
    if (s.has_rate) {
        view.summary.append({QStringLiteral("实时速度"), QStringLiteral("~") + format_tps(s.rate) + QStringLiteral(" tok/s")});
    } else if (generating && s.has_first_token && s.stall_ms > 0) {
        view.summary.append({QStringLiteral("已停顿"), format_duration(s.stall_ms)});
    } else if (generating || waiting) {
        const qint64 delay = s.has_first_token ? s.first_token_delay_ms : (waiting ? s.elapsed_ms : -1);
        if (delay >= 0)
            view.summary.append({QStringLiteral("首字延迟"), format_duration(delay)});
    } else {
        const StatItem *settled_speed = nullptr;
        for (const StatItem &item : view.items) {
            if (item.label == QStringLiteral("准确速度") || item.label == QStringLiteral("估算速度")) {
                settled_speed = &item;
                break;
            }
        }
        if (settled_speed) {
            view.summary.append({QStringLiteral("平均速度"), settled_speed->value});
        } else if (last.valid && last.has_first_token) {
            view.summary.append({QStringLiteral("首字延迟"), format_duration(last.first_token_ms - last.start_ms)});
        }
    }
    if (generating) {
        view.summary.append({QStringLiteral("实时输出"), QString(s.exact ? QString() : QStringLiteral("~"))
                                                              + format_int(s.output_tokens) + QStringLiteral(" token")});
    } else if (last.has_actual) {
        view.summary.append({QStringLiteral("输出"), format_int(static_cast<double>(last.actual_tokens)) + QStringLiteral(" token")});
    } else if (s.has_output && s.output_tokens > 0) {
        view.summary.append({QStringLiteral("输出"), QString(s.exact ? QString() : QStringLiteral("~"))
                                                      + format_int(s.output_tokens) + QStringLiteral(" token")});
    }
    view.icon_label = view.summary.isEmpty() ? QStringLiteral("空闲") : view.summary.first().label;
    return view;
}

/**
 * @brief       生成会话统计胶囊视图（对应 harness sessionStats）
 *
 * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 快照
 * @return      胶囊视图
 * @doxygen_sig_fp d8bfe64dff9b42ac
 */
TokenStatsLine::PillView TokenStatsLine::build_activity_view(const LiveTokenStatsSnapshot &snapshot) const
{
    PillView view;
    const SessionStatsTotals &st = snapshot.session_stats;
    view.visible = (st.steps > 0);
    if (!view.visible)
        return view;
    const QString counts = QStringLiteral("%1 轮 %2 步").arg(st.turns).arg(st.steps);
    QString speed;
    if (st.decode_ms > 0) {
        const double tps = static_cast<double>(st.decode_tokens) / (static_cast<double>(st.decode_ms) / 1000.0);
        speed = format_tps_compact(tps) + QStringLiteral(" tok/s");
    }
    view.summary.append({QStringLiteral("会话统计"), counts});
    if (!speed.isEmpty())
        view.summary.append({QStringLiteral("输出速度"), speed});
    view.icon_label = QStringLiteral("速度");
    view.panel_title_value = counts;
    if (st.llm_ms > 0)
        view.items.append({QStringLiteral("模型用时"), format_session_duration(st.llm_ms)});
    if (st.tool_ms > 0)
        view.items.append({QStringLiteral("工具调用用时"), format_session_duration(st.tool_ms)});
    if (st.ttft_steps > 0)
        view.items.append({QStringLiteral("首 token 平均（TTFT）"),
                           format_session_duration(st.ttft_ms / st.ttft_steps)});
    if (!speed.isEmpty())
        view.items.append({QStringLiteral("输出速度（TPS）"), speed});
    view.detailed = !view.items.isEmpty();
    return view;
}

/**
 * @brief       生成 Token 用量胶囊视图（对应 harness tokenUsage）
 *
 * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 快照
 * @return      胶囊视图
 * @doxygen_sig_fp e41b82d19caabcfd
 */
TokenStatsLine::PillView TokenStatsLine::build_usage_view(const LiveTokenStatsSnapshot &snapshot) const
{
    PillView view;
    const TokenUsageTotals &u = snapshot.token_usage;
    const qint64 billed_input = u.uncached_input_tokens + u.cache_read_tokens + u.cache_write_tokens;
    view.visible = !(billed_input == 0 && u.output_tokens == 0);
    if (!view.visible)
        return view;
    const qint64 total = billed_input + u.output_tokens;
    const QString cache_hit = format_cache_hit_percent(u.cache_read_tokens, billed_input);
    view.summary.append({QStringLiteral("Token 用量"), format_tokens(static_cast<double>(total)) + QStringLiteral(" tok")});
    if (!cache_hit.isEmpty())
        view.summary.append({QStringLiteral("缓存命中"), QStringLiteral("缓存命中 %1%").arg(cache_hit)});
    view.icon_label = QStringLiteral("token");
    view.panel_title_value = format_exact_tokens(total) + QStringLiteral(" tok");
    if (!cache_hit.isEmpty())
        view.items.append({QStringLiteral("缓存命中"), cache_hit + QStringLiteral("%")});
    view.items.append({QStringLiteral("未缓存输入"), format_exact_tokens(u.uncached_input_tokens) + QStringLiteral(" tok")});
    view.items.append({QStringLiteral("缓存读取"), format_exact_tokens(u.cache_read_tokens) + QStringLiteral(" tok")});
    if (u.cache_write_tokens != 0)
        view.items.append({QStringLiteral("缓存写入"), format_exact_tokens(u.cache_write_tokens) + QStringLiteral(" tok")});
    view.items.append({QStringLiteral("输出"), format_exact_tokens(u.output_tokens) + QStringLiteral(" tok")});
    view.detailed = true;
    return view;
}

/**
 * @brief       按最新快照刷新全部胶囊与已打开的详情面板
 *
 * @param[in]   {snapshot} const LiveTokenStatsSnapshot& 实时快照
 * @return      none
 * @doxygen_sig_fp 28456f986133bbc9
 */
void TokenStatsLine::set_snapshot(const LiveTokenStatsSnapshot &snapshot)
{
    m_activity_view = build_activity_view(snapshot);
    m_usage_view = build_usage_view(snapshot);
    m_live_view = build_live_view(snapshot);
    apply_pill(m_activity_pill, m_activity_view);
    apply_pill(m_usage_pill, m_usage_view);
    apply_pill(m_live_pill, m_live_view);
    if (m_panel_kind != PanelKind::None)
        refresh_panel();
}

/**
 * @brief       打开或切换详情面板
 *
 * @param[in]   {kind} PanelKind 面板类型
 * @param[in]   {anchor} QToolButton* 锚点胶囊
 * @return      none
 * @doxygen_sig_fp ab421e3eba5b0f3d
 */
void TokenStatsLine::open_panel(PanelKind kind, QToolButton *anchor)
{
    if (m_panel_kind == kind && m_popup->isVisible()) {
        hide_panel();
        return;
    }
    m_panel_kind = kind;
    m_panel_anchor = anchor;
    refresh_panel();
}

/**
 * @brief       按当前快照重建并定位已打开的详情面板
 *
 * @return      none
 * @doxygen_sig_fp 6d6fc58819a09a93
 */
void TokenStatsLine::refresh_panel()
{
    const PillView *view = nullptr;
    QString title;
    QString icon_label;
    if (m_panel_kind == PanelKind::Live) {
        view = &m_live_view;
        title = QStringLiteral("实时 token 统计");
        icon_label = m_live_view.icon_label;
    } else if (m_panel_kind == PanelKind::Activity) {
        view = &m_activity_view;
        title = QStringLiteral("会话统计");
        icon_label = QStringLiteral("速度");
    } else if (m_panel_kind == PanelKind::Usage) {
        view = &m_usage_view;
        title = QStringLiteral("Token 用量");
        icon_label = QStringLiteral("token");
    }
    if (!view || !m_panel_anchor || !view->visible || !view->detailed || view->items.isEmpty()) {
        hide_panel();
        return;
    }
    while (QLayoutItem *item = m_panel_grid->takeAt(0)) {
        if (item->widget())
            item->widget()->deleteLater();
        delete item;
    }
    int row = 0;
    for (const StatItem &item : view->items) {
        QLabel *label = new QLabel(item.label, m_popup);
        label->setStyleSheet(QStringLiteral("color:#8c959f;font-size:12px;background:transparent;border:none;"));
        QLabel *value = new QLabel(item.value, m_popup);
        value->setStyleSheet(QStringLiteral("color:#57606a;font-size:12px;background:transparent;border:none;"));
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_panel_grid->addWidget(label, row, 0);
        m_panel_grid->addWidget(value, row, 1);
        ++row;
    }
    m_panel_icon->setPixmap(make_stat_icon(icon_label).pixmap(kPillIconSize, kPillIconSize));
    m_panel_title->setText(title);
    m_panel_value->setText(view->panel_title_value);
    m_panel_value->setVisible(!view->panel_title_value.isEmpty());

    m_popup->adjustSize();
    const QSize hint = m_popup->sizeHint();
    const int w = qMax(300, qMin(440, hint.width()));
    const int h = hint.height();
    const QPoint origin = m_panel_anchor->mapToGlobal(QPoint(0, 0));
    QScreen *screen = QGuiApplication::screenAt(origin);
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    const int x = qMax(avail.left() + 12, qMin(origin.x(), avail.right() + 1 - 12 - w));
    int y = origin.y() - h - 6;
    if (y < avail.top() + 12)
        y = avail.top() + 12;
    m_popup->setGeometry(x, y, w, h);
    m_popup->show();
    m_popup->raise();
}

/**
 * @brief       收起详情面板
 *
 * @return      none
 * @doxygen_sig_fp 0060dde912182b0a
 */
void TokenStatsLine::hide_panel()
{
    m_panel_kind = PanelKind::None;
    m_panel_anchor = nullptr;
    m_popup->hide();
}

/**
 * @brief       监听详情面板按键与隐藏事件
 *
 * @param[in]   {watched} QObject* 被监听对象
 * @param[in]   {event} QEvent* 事件
 * @return      是否已处理
 * @doxygen_sig_fp 271b75fd8de25e36
 */
bool TokenStatsLine::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_popup) {
        if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
            hide_panel();
            return true;
        }
        if (event->type() == QEvent::Hide) {
            m_panel_kind = PanelKind::None;
            m_panel_anchor = nullptr;
        }
    }
    return QWidget::eventFilter(watched, event);
}
