/**
 * @file        deepseek_tokenizer.cpp
 * @brief       DeepSeek V4 字节级 BPE 分词、增量统计、JSON 反转义与 DSML 还原实现
 * @author      lch
 * @version     1.0
 * @date        20261229
 *
 * @copyright   Copyright (c) 2026 by lch, All Rights Reserved.
 *
 * @par         修改日志:
 * <table>
 * <tr><th>Date        <th>Version   <th>Author    <th>Description
 * <tr><td>20261229    <td>1.0       <td>lch       <td>创建（移植自 dsh-live-token-stats 插件）
 * </table>
 */
#include "deepseek_tokenizer.h"

#include <QByteArray>
#include <QDataStream>
#include <QFile>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <queue>

namespace {

const QChar kPairSeparator(0x1F);
const int kMaxTailChars = 4096;
const int kMaxAddedTokenCodepoints = 36;

/// 把 Unicode 码点数组还原为 QString（处理代理对）
/**
 * @brief       把 Unicode 码点数组还原为 QString（处理代理对）
 *
 * @param[in]   {cps} const QVector<uint>& const QVector<uint>& 码点数组
 * @return      字符串结果
 * @doxygen_sig_fp 741acabc0a7d9ab5
 */
QString string_from_codepoints(const QVector<uint> &cps)
{
    QString s;
    s.reserve(cps.size());
    for (uint cp : cps) {
        if (cp <= 0xFFFF) {
            s += QChar(static_cast<ushort>(cp));
        } else {
            const uint v = cp - 0x10000;
            s += QChar(static_cast<ushort>(0xD800 + (v >> 10)));
            s += QChar(static_cast<ushort>(0xDC00 + (v & 0x3FF)));
        }
    }
    return s;
}

/**
 * @brief       字节到 ByteLevel unicode 字符的映射表
 *
 * @return      256 项映射表
 * @doxygen_sig_fp 85931a9c4b36c2c5
 */
const QVector<QChar> &byte_to_unicode()
{
    static const QVector<QChar> map = []() {
        QVector<QChar> m(256);
        QSet<int> native;
        auto fill_range = [&m, &native](int lo, int hi) {
            for (int b = lo; b <= hi; ++b) {
                m[b] = QChar(static_cast<ushort>(b));
                native.insert(b);
            }
        };
        fill_range(0x21, 0x7e);
        fill_range(0xa1, 0xac);
        fill_range(0xae, 0xff);
        int next = 0;
        for (int b = 0; b < 256; ++b) {
            if (!native.contains(b)) {
                m[b] = QChar(static_cast<ushort>(256 + next));
                ++next;
            }
        }
        return m;
    }();
    return map;
}

/// 数字 1~3 位独立成段的正则
/**
 * @brief       数字 1~3 位独立成段的正则
 *
 * @return      正则引用
 * @doxygen_sig_fp d98ad458a743e08e
 */
const QRegularExpression &re_digits()
{
    static const QRegularExpression re(QStringLiteral("\\p{N}{1,3}"),
                                       QRegularExpression::UseUnicodePropertiesOption);
    return re;
}

/// 连续 CJK 字符合并成段的正则
/**
 * @brief       连续 CJK 字符合并成段的正则
 *
 * @return      正则引用
 * @doxygen_sig_fp 7f0bb9223e58a374
 */
const QRegularExpression &re_cjk()
{
    static const QRegularExpression re(QStringLiteral("[一-龥぀-ゟ゠-ヿ]+"),
                                       QRegularExpression::UseUnicodePropertiesOption);
    return re;
}

/// 词级预分词正则，与 HF tokenizer.json 及 Rust 实现保持同源
/**
 * @brief       词级预分词正则
 *
 * @return      正则引用
 * @doxygen_sig_fp 62d42fc4e9231d95
 */
const QRegularExpression &re_words()
{
    static const QRegularExpression re(
        QStringLiteral(
            R"re([!"#$%&'()*+,\-./:;<=>?@\[\\\]^_`{|}~][A-Za-z]+|[^\r\n\p{L}\p{P}\p{S}]?[\p{L}\p{M}]+| ?[\p{P}\p{S}]+[\r\n]*|\s*[\r\n]+|\s+(?!\S)|\s+)re"),
        QRegularExpression::UseUnicodePropertiesOption);
    return re;
}

/**
 * @brief       按正则保持匹配内容切分为段（HF Split behavior=Isolated 语义）
 *
 * @param[in]   {text} const QString& 原始文本
 * @param[in]   {re} const QRegularExpression& 切分正则
 * @return      段列表
 * @doxygen_sig_fp 603faa53d7ca0763
 */
QStringList split_keep(const QString &text, const QRegularExpression &re)
{
    QStringList out;
    int last = 0;
    auto it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const int start = m.capturedStart();
        const int end = start + m.capturedLength();
        if (start > last)
            out.append(text.mid(last, start - last));
        out.append(m.captured(0));
        last = end;
    }
    if (last < text.size())
        out.append(text.mid(last));
    return out;
}

/// 预分词单段结果
struct TokenSegment {
    QString text; ///< 段文本
    bool added = false; ///< 是否为 added token 独立段
};

} // namespace

struct DeepSeekTokenizer::Impl {
    struct TrieNode {
        QHash<uint, int> next;
        bool terminal = false;
    };

    QHash<QString, int> rank;
    QVector<TrieNode> trie;
    QSet<uint> added_first_chars;

    /**
     * @brief       从词表二进制资源加载 merges 与 added tokens
     *
     * @param[in]   {resource_path} const QString& 资源路径
     * @return      是否加载成功
     * @doxygen_sig_fp 09a430a37c55fcc9
     */
    bool load(const QString &resource_path)
    {
        QFile file(resource_path);
        if (!file.open(QIODevice::ReadOnly))
            return false;
        const QByteArray blob = file.readAll();
        if (blob.size() < 12 || blob.left(4) != QByteArrayLiteral("DSV4"))
            return false;
        QDataStream ds(blob);
        ds.setByteOrder(QDataStream::LittleEndian);
        ds.skipRawData(4);
        quint32 version = 0;
        quint32 merge_count = 0;
        ds >> version >> merge_count;
        if (version != 1 || ds.status() != QDataStream::Ok)
            return false;
        rank.reserve(static_cast<int>(merge_count));
        auto read_string = [&ds]() -> QString {
            quint16 len = 0;
            ds >> len;
            QByteArray bytes(len, Qt::Uninitialized);
            if (len > 0 && ds.readRawData(bytes.data(), len) != len)
                return QString();
            return QString::fromUtf8(bytes);
        };
        for (quint32 i = 0; i < merge_count; ++i) {
            const QString a = read_string();
            const QString b = read_string();
            if (ds.status() != QDataStream::Ok)
                return false;
            rank.insert(a + kPairSeparator + b, static_cast<int>(i));
        }
        quint32 added_count = 0;
        ds >> added_count;
        trie.append(TrieNode());
        for (quint32 i = 0; i < added_count; ++i) {
            const QString content = read_string();
            if (ds.status() != QDataStream::Ok)
                return false;
            if (content.isEmpty())
                continue;
            const QVector<uint> cps = content.toUcs4();
            added_first_chars.insert(cps.first());
            int node = 0;
            for (uint cp : cps) {
                auto it = trie[node].next.find(cp);
                if (it == trie[node].next.end()) {
                    const int new_index = trie.size();
                    trie[node].next.insert(cp, new_index);
                    trie.append(TrieNode());
                    node = new_index;
                } else {
                    node = it.value();
                }
            }
            trie[node].terminal = true;
        }
        return ds.status() == QDataStream::Ok;
    }

    /**
     * @brief       在码点序列指定位置匹配最长 added token 前缀
     *
     * @param[in]   {cps} const QVector<uint>& 码点序列
     * @param[in]   {pos} int 起始位置
     * @return      最长匹配的码点数，未命中返回 0
     * @doxygen_sig_fp 398db2fd911882c0
     */
    int match_added_at(const QVector<uint> &cps, int pos) const
    {
        int node = 0;
        int best = 0;
        for (int i = pos; i < cps.size(); ++i) {
            const auto it = trie.at(node).next.find(cps.at(i));
            if (it == trie.at(node).next.constEnd())
                break;
            node = it.value();
            if (trie.at(node).terminal)
                best = i - pos + 1;
        }
        return best;
    }

    /**
     * @brief       找到末尾可能被补全为 added token 的最左窗口起点
     *
     * @param[in]   {cps} const QVector<uint>& 码点序列
     * @return      窗口起点索引，无潜在前缀时返回码点总数
     * @doxygen_sig_fp 63b049096db58db2
     */
    int potential_window_start(const QVector<uint> &cps) const
    {
        const int total = cps.size();
        const int lo = std::max(0, total - kMaxAddedTokenCodepoints);
        for (int i = lo; i < total; ++i) {
            if (!added_first_chars.contains(cps.at(i)))
                continue;
            int node = 0;
            bool reached_end = true;
            for (int j = i; j < total; ++j) {
                const auto it = trie.at(node).next.find(cps.at(j));
                if (it == trie.at(node).next.constEnd()) {
                    reached_end = false;
                    break;
                }
                node = it.value();
            }
            if (reached_end)
                return i;
        }
        return total;
    }

    /**
     * @brief       对一段文本做三路预分词并返回各段文本
     *
     * @param[in]   {text} const QString& 文本
     * @return      预分词段列表
     * @doxygen_sig_fp 50f3ca27be88746e
     */
    QStringList pre_tokenize(const QString &text) const
    {
        QStringList result;
        const QStringList digits = split_keep(text, re_digits());
        for (const QString &d : digits) {
            const QStringList cjk = split_keep(d, re_cjk());
            for (const QString &c : cjk) {
                const QStringList words = split_keep(c, re_words());
                for (const QString &w : words)
                    result.append(w);
            }
        }
        return result;
    }

    /**
     * @brief       对单个预分词段执行 BPE 合并并返回 token 数
     *
     * @param[in]   {text} const QString& 段文本
     * @return      token 数
     * @doxygen_sig_fp 39e7ef8649433516
     */
    int bpe_merge_count(const QString &text) const
    {
        const QByteArray bytes = text.toUtf8();
        const int n = bytes.size();
        if (n == 0)
            return 0;
        struct Node {
            QString str;
            int prev = -1;
            int next = -1;
            bool dead = false;
        };
        const QVector<QChar> &byte_map = byte_to_unicode();
        QVector<Node> nodes;
        nodes.reserve(n * 2);
        for (int i = 0; i < n; ++i) {
            Node nd;
            nd.str = QString(byte_map.at(static_cast<uchar>(bytes.at(i))));
            nd.prev = i - 1;
            nd.next = (i + 1 < n) ? (i + 1) : -1;
            nodes.append(nd);
        }
        auto pair_rank = [this, &nodes](int left) -> int {
            if (left < 0 || left >= nodes.size())
                return -1;
            const int right = nodes.at(left).next;
            if (right < 0)
                return -1;
            return rank.value(nodes.at(left).str + kPairSeparator + nodes.at(right).str, -1);
        };
        struct HeapItem {
            int rank = 0;
            int left = 0;
        };
        struct HeapCmp {
            bool operator()(const HeapItem &a, const HeapItem &b) const
            {
                if (a.rank != b.rank)
                    return a.rank > b.rank;
                return a.left > b.left;
            }
        };
        std::priority_queue<HeapItem, QVector<HeapItem>, HeapCmp> heap;
        for (int i = 0; i + 1 < n; ++i) {
            const int r = pair_rank(i);
            if (r >= 0)
                heap.push({r, i});
        }
        int alive = n;
        while (!heap.empty()) {
            const HeapItem top = heap.top();
            heap.pop();
            const int l = top.left;
            if (l < 0 || l >= nodes.size())
                continue;
            const int r = nodes.at(l).next;
            if (r < 0 || nodes.at(l).dead || nodes.at(r).dead)
                continue;
            if (pair_rank(l) != top.rank)
                continue;
            const int prev = nodes.at(l).prev;
            const int next = nodes.at(r).next;
            Node merged;
            merged.str = nodes.at(l).str + nodes.at(r).str;
            merged.prev = prev;
            merged.next = next;
            nodes[l].dead = true;
            nodes[r].dead = true;
            const int new_index = nodes.size();
            nodes.append(merged);
            --alive;
            if (prev >= 0) {
                nodes[prev].next = new_index;
                const int pr = pair_rank(prev);
                if (pr >= 0)
                    heap.push({pr, prev});
            }
            if (next >= 0) {
                nodes[next].prev = new_index;
                const int nr = pair_rank(new_index);
                if (nr >= 0)
                    heap.push({nr, new_index});
            }
        }
        return alive;
    }

    /**
     * @brief       先按 added tokens 最长前缀切分，再对普通文本做预分词
     *
     * @param[in]   {text} const QString& 文本
     * @return      有序的段列表
     * @doxygen_sig_fp 1afcdd475b8ed60f
     */
    QVector<TokenSegment> split_with_added(const QString &text) const
    {
        QVector<TokenSegment> out;
        if (text.isEmpty())
            return out;
        const QVector<uint> cps = text.toUcs4();
        auto flush_bpe = [this, &out, &cps](int from, int to) {
            if (from >= to)
                return;
            const QString slice = string_from_codepoints(cps.mid(from, to - from));
            const QStringList parts = pre_tokenize(slice);
            for (const QString &p : parts) {
                TokenSegment seg;
                seg.text = p;
                seg.added = false;
                out.append(seg);
            }
        };
        int i = 0;
        int seg_start = 0;
        while (i < cps.size()) {
            const int len = match_added_at(cps, i);
            if (len > 0) {
                flush_bpe(seg_start, i);
                TokenSegment seg;
                seg.text = string_from_codepoints(cps.mid(i, len));
                seg.added = true;
                out.append(seg);
                i += len;
                seg_start = i;
            } else {
                ++i;
            }
        }
        flush_bpe(seg_start, cps.size());
        return out;
    }

    /**
     * @brief       统计单个段的 token 数
     *
     * @param[in]   {seg} const TokenSegment& 段
     * @return      token 数
     * @doxygen_sig_fp f509804f1994c2b1
     */
    int segment_count(const TokenSegment &seg) const
    {
        return seg.added ? 1 : bpe_merge_count(seg.text);
    }

    /**
     * @brief       对标量文本统计 token 数
     *
     * @param[in]   {text} const QString& 文本
     * @return      token 数
     * @doxygen_sig_fp 69465946ef31f051
     */
    int token_count(const QString &text) const
    {
        int count = 0;
        for (const TokenSegment &seg : split_with_added(text))
            count += segment_count(seg);
        return count;
    }

    /**
     * @brief       超长尾段截断：保留末尾整段并把前部按整段结算
     *
     * @param[in]   {buffer} const QString& 当前尾段
     * @param[out]  {dropped} int* 被丢弃并结算的 token 数
     * @return      保留的新尾段
     * @doxygen_sig_fp 87b9c4869dc16ef7
     */
    QString truncate_tail(const QString &buffer, int *dropped) const
    {
        const QVector<TokenSegment> segs = split_with_added(buffer);
        QString keep;
        int kept_start = segs.size();
        int acc = 0;
        for (int i = segs.size() - 1; i >= 0; --i) {
            const TokenSegment &s = segs.at(i);
            if (!keep.isEmpty() && acc + s.text.size() > kMaxTailChars)
                break;
            keep = s.text + keep;
            kept_start = i;
            acc += s.text.size();
        }
        int sum = 0;
        for (int i = 0; i < kept_start; ++i)
            sum += segment_count(segs.at(i));
        if (dropped)
            *dropped = sum;
        return keep;
    }
};

/**
 * @brief       构造分词器并加载内置词表资源
 *
 * @param[in]   {resource_path} const QString& 词表资源路径
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp ce2b017ba38fe880
 */
DeepSeekTokenizer::DeepSeekTokenizer(const QString &resource_path)
    : m_impl(std::make_unique<Impl>())
{
    m_impl->load(resource_path);
}

/**
 * @brief       析构 DeepSeekTokenizer 对象
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp bd11c95ab68ac9ae
 */
DeepSeekTokenizer::~DeepSeekTokenizer() = default;

/**
 * @brief       获取全局分词器单例（首次调用加载内置词表）
 *
 * @return      分词器引用
 * @doxygen_sig_fp 785e1c93d8b00776
 */
const DeepSeekTokenizer &DeepSeekTokenizer::instance()
{
    static const DeepSeekTokenizer inst(QStringLiteral(":/tokenizer/deepseek_v4.bin"));
    return inst;
}

/**
 * @brief       统计任意文本的 token 数
 *
 * @param[in]   {text} const QString& 待切分文本
 * @return      token 数量
 * @doxygen_sig_fp 9717f74c514a958a
 */
int DeepSeekTokenizer::token_count(const QString &text) const
{
    return m_impl->token_count(text);
}

/**
 * @brief       计算增量切分状态当前的绝对 token 数
 *
 * @param[in]   {state} const TokenIncrementalState& 增量状态
 * @return      token 数量
 * @doxygen_sig_fp f604e78d5738dd5d
 */
int DeepSeekTokenizer::incremental_total(const TokenIncrementalState &state) const
{
    return state.counted + (state.buffer.isEmpty() ? 0 : m_impl->token_count(state.buffer));
}

/**
 * @brief       向增量状态喂入一段文本并返回新状态与本次新增 token 数
 *
 * @param[in]   {state} const TokenIncrementalState& 原状态
 * @param[in]   {text} const QString& 新增文本
 * @return      包含新状态与新增 token 数的结果
 * @doxygen_sig_fp a6da2f0e7a37aa0f
 */
TokenIncrementalResult DeepSeekTokenizer::incremental_feed(const TokenIncrementalState &state,
                                                            const QString &text) const
{
    if (text.isEmpty())
        return {state, 0};
    const QString combined = state.buffer + text;
    const QVector<uint> cps = combined.toUcs4();
    const int win_start = m_impl->potential_window_start(cps);
    if (win_start < cps.size()) {
        // 文本末尾处于未闭合的 added token 前缀，整段保留等待下一帧补全或中断
        if (combined.size() > kMaxTailChars) {
            int dropped = 0;
            const QString buffer = m_impl->truncate_tail(combined, &dropped);
            return {{buffer, state.counted + dropped}, dropped};
        }
        return {{combined, state.counted}, 0};
    }
    QVector<TokenSegment> segs = m_impl->split_with_added(combined);
    if (segs.isEmpty())
        return {state, 0};
    const TokenSegment tail = segs.takeLast();
    int added = 0;
    for (const TokenSegment &s : segs)
        added += m_impl->segment_count(s);
    QString buffer = tail.text;
    int counted = state.counted + added;
    if (buffer.size() > kMaxTailChars) {
        int dropped = 0;
        buffer = m_impl->truncate_tail(buffer, &dropped);
        counted += dropped;
    }
    return {{buffer, counted}, added};
}

/**
 * @brief       JSON 字符串片段流式反转义
 *
 * @param[in,out] {state} TokenUnescapeState* 反转义状态
 * @param[in]   {fragment} const QString& 新增片段
 * @return      本次可立即输出的文本
 * @doxygen_sig_fp cfc357cf7976f686
 */
QString unescape_feed(TokenUnescapeState *state, const QString &fragment)
{
    const QString s = state->tail + fragment;
    QString out;
    int i = 0;
    while (i < s.size()) {
        const QChar c = s.at(i);
        if (c != QLatin1Char('\\')) {
            out += c;
            ++i;
            continue;
        }
        if (i == s.size() - 1) {
            state->tail = QStringLiteral("\\");
            return out;
        }
        const QChar n = s.at(i + 1);
        if (n == QLatin1Char('u')) {
            const QString hex = s.mid(i + 2, 4);
            if (hex.size() < 4) {
                state->tail = s.mid(i);
                return out;
            }
            bool valid = true;
            for (const QChar h : hex) {
                if (!h.isDigit() && !(h.toLower().unicode() >= 'a' && h.toLower().unicode() <= 'f')) {
                    valid = false;
                    break;
                }
            }
            if (!valid) {
                out += QStringLiteral("\\u");
                i += 2;
                continue;
            }
            out += QChar(static_cast<ushort>(hex.toUInt(nullptr, 16)));
            i += 6;
            continue;
        }
        switch (n.unicode()) {
        case 'n': out += QLatin1Char('\n'); break;
        case 'r': out += QLatin1Char('\r'); break;
        case 't': out += QLatin1Char('\t'); break;
        case 'b': out += QLatin1Char('\b'); break;
        case 'f': out += QLatin1Char('\f'); break;
        case '\\': out += QLatin1Char('\\'); break;
        case '"': out += QLatin1Char('"'); break;
        case '/': out += QLatin1Char('/'); break;
        default: out += s.mid(i, 2); break;
        }
        i += 2;
    }
    state->tail.clear();
    return out;
}

// --- DSML 工具调用还原 ---

namespace {

enum class DsmlPhase { Open, KeyOrEnd, Key, Colon, Val, Str, Compound, Prim, After, Done, Fallback };

struct DsmlCallState {
    QString name;
    bool opened = false;
    bool closed = false;
    bool has_param = false;
    DsmlPhase phase = DsmlPhase::Open;
    QString key_buf;
    TokenUnescapeState esc;
    int bs_run = 0;
    int nest_depth = 0;
    bool nest_in_str = false;
    bool nest_esc = false;
};

struct JsonStringScan {
    int end = 0;
    bool closed = false;
    int bs_run = 0;
};

/**
 * @brief       跳过 JSON 空白字符
 *
 * @param[in]   {s} const QString& 文本
 * @param[in]   {start} int 起始位置
 * @return      首个非空白字符下标
 * @doxygen_sig_fp a336bad814672035
 */
int skip_json_ws(const QString &s, int start)
{
    int i = start;
    while (i < s.size()) {
        const QChar c = s.at(i);
        if (c != QLatin1Char(' ') && c != QLatin1Char('\t') && c != QLatin1Char('\n') && c != QLatin1Char('\r'))
            break;
        ++i;
    }
    return i;
}

/**
 * @brief       扫描 JSON 引号字符串直到未转义引号或片段结尾
 *
 * @param[in]   {s} const QString& 当前帧文本
 * @param[in]   {start} int 起始位置
 * @param[in]   {bs_run} int 帧首连续反斜杠计数
 * @return      扫描结果
 * @doxygen_sig_fp 90478b1729d9be09
 */
JsonStringScan scan_json_string(const QString &s, int start, int bs_run)
{
    JsonStringScan result;
    int i = start;
    while (i < s.size()) {
        const QChar ch = s.at(i);
        if (ch == QLatin1Char('"') && bs_run % 2 == 0) {
            result.end = i;
            result.closed = true;
            result.bs_run = 0;
            return result;
        }
        bs_run = (ch == QLatin1Char('\\')) ? (bs_run + 1) : 0;
        ++i;
    }
    result.end = i;
    result.closed = false;
    result.bs_run = bs_run;
    return result;
}

/**
 * @brief       反转义一段文本并追加到工具调用的状态机
 *
 * @param[in,out] {call} DsmlCallState& 调用状态
 * @param[in]   {text} const QString& 待反转义文本
 * @return      解码文本
 * @doxygen_sig_fp 85de0395d9b7a8d4
 */
QString dsml_fallback(DsmlCallState &call, const QString &text)
{
    if (call.phase != DsmlPhase::Fallback) {
        call.phase = DsmlPhase::Fallback;
        call.esc = TokenUnescapeState();
        call.bs_run = 0;
    }
    if (text.isEmpty())
        return QString();
    return unescape_feed(&call.esc, text);
}

/**
 * @brief       结束当前参数标签
 *
 * @param[in,out] {call} DsmlCallState& 调用状态
 * @return      闭合标签文本
 * @doxygen_sig_fp dafc3979238940f7
 */
QString dsml_close_param(DsmlCallState &call)
{
    QString out;
    if (!call.esc.tail.isEmpty()) {
        out += call.esc.tail;
        call.esc = TokenUnescapeState();
    }
    call.bs_run = 0;
    return out + QStringLiteral("</｜DSML｜ parameter>\n");
}

/**
 * @brief       结束当前工具调用
 *
 * @param[in,out] {call} DsmlCallState& 调用状态
 * @return      闭合标签文本
 * @doxygen_sig_fp b07973f650e80dfd
 */
QString dsml_close_invoke(DsmlCallState &call)
{
    call.phase = DsmlPhase::Done;
    if (call.closed)
        return QString();
    call.closed = true;
    return call.has_param ? QStringLiteral("</｜DSML｜ invoke>\n")
                          : QStringLiteral("\n</｜DSML｜ invoke>\n");
}

/**
 * @brief       处理当前处于键/字符串扫描阶段的增量
 *
 * @param[in,out] {call} DsmlCallState& 调用状态
 * @param[in]   {delta} const QString& 当前帧增量
 * @param[in,out] {i} int& 当前扫描位置
 * @return      输出文本
 * @doxygen_sig_fp 86b715199466dfd6
 */
QString dsml_scan_string(DsmlCallState &call, const QString &delta, int &i)
{
    const bool is_key = (call.phase == DsmlPhase::Key);
    const JsonStringScan scan = scan_json_string(delta, i, call.bs_run);
    call.bs_run = scan.bs_run;
    QString out;
    if (scan.end > i) {
        const QString decoded = unescape_feed(&call.esc, delta.mid(i, scan.end - i));
        if (is_key)
            call.key_buf += decoded;
        else
            out += decoded;
    }
    i = scan.end;
    if (scan.closed) {
        if (is_key) {
            if (!call.esc.tail.isEmpty()) {
                call.key_buf += call.esc.tail;
                call.esc = TokenUnescapeState();
            }
            call.phase = DsmlPhase::Colon;
        } else {
            out += dsml_close_param(call);
            call.phase = DsmlPhase::After;
        }
        ++i;
    }
    return out;
}

/**
 * @brief       处理嵌套对象/数组参数扫描阶段的增量
 *
 * @param[in,out] {call} DsmlCallState& 调用状态
 * @param[in]   {delta} const QString& 当前帧增量
 * @param[in,out] {i} int& 当前扫描位置
 * @return      输出文本
 * @doxygen_sig_fp 6fe4e5ffea8eafcc
 */
QString dsml_scan_compound(DsmlCallState &call, const QString &delta, int &i)
{
    const int start = i;
    bool closed = false;
    while (i < delta.size()) {
        const QChar ch = delta.at(i);
        if (call.nest_in_str) {
            if (call.nest_esc)
                call.nest_esc = false;
            else if (ch == QLatin1Char('\\'))
                call.nest_esc = true;
            else if (ch == QLatin1Char('"'))
                call.nest_in_str = false;
        } else if (ch == QLatin1Char('"')) {
            call.nest_in_str = true;
        } else if (ch == QLatin1Char('{') || ch == QLatin1Char('[')) {
            ++call.nest_depth;
        } else if (ch == QLatin1Char('}') || ch == QLatin1Char(']')) {
            --call.nest_depth;
            if (call.nest_depth == 0) {
                ++i;
                closed = true;
                break;
            }
        }
        ++i;
    }
    QString out = (i > start) ? delta.mid(start, i - start) : QString();
    if (closed) {
        out += dsml_close_param(call);
        call.phase = DsmlPhase::After;
    }
    return out;
}

/**
 * @brief       处理原始值（数字/布尔/null）参数扫描阶段的增量
 *
 * @param[in,out] {call} DsmlCallState& 调用状态
 * @param[in]   {delta} const QString& 当前帧增量
 * @param[in,out] {i} int& 当前扫描位置
 * @return      输出文本
 * @doxygen_sig_fp ae5c9f5ccb9e29a7
 */
QString dsml_scan_prim(DsmlCallState &call, const QString &delta, int &i)
{
    const int start = i;
    QChar ended;
    bool has_end = false;
    while (i < delta.size()) {
        const QChar ch = delta.at(i);
        if (ch == QLatin1Char(',') || ch == QLatin1Char('}') || ch == QLatin1Char(' ')
            || ch == QLatin1Char('\t') || ch == QLatin1Char('\n') || ch == QLatin1Char('\r')) {
            ended = ch;
            has_end = true;
            break;
        }
        ++i;
    }
    QString out = (i > start) ? delta.mid(start, i - start) : QString();
    if (has_end) {
        out += dsml_close_param(call);
        if (ended == QLatin1Char(','))
            call.phase = DsmlPhase::KeyOrEnd;
        else if (ended == QLatin1Char('}'))
            out += dsml_close_invoke(call);
        else
            call.phase = DsmlPhase::After;
        ++i;
    }
    return out;
}

/**
 * @brief       处理结构字符阶段的单个字符
 *
 * @param[in,out] {call} DsmlCallState& 调用状态
 * @param[in]   {delta} const QString& 当前帧增量
 * @param[in,out] {i} int& 当前扫描位置
 * @return      输出文本；未进入结构分支时返回空串并由调用方判断是否回退
 * @doxygen_sig_fp de91918a24f44f01
 */
QString dsml_scan_structural(DsmlCallState &call, const QString &delta, int &i)
{
    const QChar ch = delta.at(i);
    if (call.phase == DsmlPhase::Open) {
        if (ch != QLatin1Char('{'))
            return dsml_fallback(call, delta.mid(i));
        call.phase = DsmlPhase::KeyOrEnd;
        ++i;
        return QString();
    }
    if (call.phase == DsmlPhase::KeyOrEnd) {
        if (ch == QLatin1Char(',')) {
            ++i;
        } else if (ch == QLatin1Char('}')) {
            const QString out = dsml_close_invoke(call);
            ++i;
            return out;
        } else if (ch == QLatin1Char('"')) {
            call.phase = DsmlPhase::Key;
            call.key_buf.clear();
            call.esc = TokenUnescapeState();
            call.bs_run = 0;
            ++i;
        } else {
            return dsml_fallback(call, delta.mid(i));
        }
        return QString();
    }
    if (call.phase == DsmlPhase::Colon) {
        if (ch != QLatin1Char(':'))
            return dsml_fallback(call, delta.mid(i));
        call.phase = DsmlPhase::Val;
        ++i;
        return QString();
    }
    if (call.phase == DsmlPhase::Val) {
        call.has_param = true;
        if (ch == QLatin1Char('"')) {
            call.esc = TokenUnescapeState();
            call.bs_run = 0;
            call.phase = DsmlPhase::Str;
            ++i;
            return QStringLiteral("<｜DSML｜ parameter name=\"%1\" string=\"true\">").arg(call.key_buf);
        }
        if (ch == QLatin1Char('{') || ch == QLatin1Char('[')) {
            call.nest_depth = 1;
            call.nest_in_str = false;
            call.nest_esc = false;
            call.phase = DsmlPhase::Compound;
            ++i;
            return QStringLiteral("<｜DSML｜ parameter name=\"%1\" string=\"false\">%2").arg(call.key_buf, ch);
        }
        call.phase = DsmlPhase::Prim;
        return QStringLiteral("<｜DSML｜ parameter name=\"%1\" string=\"false\">").arg(call.key_buf);
    }
    // After 阶段
    if (ch == QLatin1Char(',')) {
        call.phase = DsmlPhase::KeyOrEnd;
        ++i;
        return QString();
    }
    if (ch == QLatin1Char('}')) {
        const QString out = dsml_close_invoke(call);
        ++i;
        return out;
    }
    return dsml_fallback(call, delta.mid(i));
}

} // namespace

struct DsmlToolCallFormatter::Impl {
    QHash<QString, DsmlCallState> calls;
    bool container_opened = false;
    bool container_closed = false;

    /**
     * @brief       处理结构分支与字符串/嵌套/原始值分支的状态机主循环
     *
     * @param[in,out] {call} DsmlCallState& 调用状态
     * @param[in]   {delta} const QString& 当前帧参数增量
     * @return      还原出的文本
     * @doxygen_sig_fp e7028d235984ef56
     */
    QString feed_args(DsmlCallState &call, const QString &delta)
    {
        if (call.phase == DsmlPhase::Fallback)
            return dsml_fallback(call, delta);
        QString out;
        int i = 0;
        while (i < delta.size()) {
            if (call.phase == DsmlPhase::Done)
                return out;
            const bool structural = call.phase == DsmlPhase::Open || call.phase == DsmlPhase::KeyOrEnd
                                    || call.phase == DsmlPhase::Colon || call.phase == DsmlPhase::Val
                                    || call.phase == DsmlPhase::After;
            if (structural) {
                i = skip_json_ws(delta, i);
                if (i >= delta.size())
                    return out;
                const QString piece = dsml_scan_structural(call, delta, i);
                out += piece;
                if (call.phase == DsmlPhase::Fallback || call.phase == DsmlPhase::Done)
                    return out;
                continue;
            }
            if (call.phase == DsmlPhase::Key || call.phase == DsmlPhase::Str)
                out += dsml_scan_string(call, delta, i);
            else if (call.phase == DsmlPhase::Compound)
                out += dsml_scan_compound(call, delta, i);
            else if (call.phase == DsmlPhase::Prim)
                out += dsml_scan_prim(call, delta, i);
            else
                return out;
        }
        return out;
    }
};

/**
 * @brief       构造 DSML 工具调用流式还原器
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp 7403d77654f9eeaf
 */
DsmlToolCallFormatter::DsmlToolCallFormatter()
    : m_impl(std::make_unique<Impl>())
{
}

/**
 * @brief       析构 DsmlToolCallFormatter 对象
 *
 * @return      none（构造/析构函数，无返回值）
 * @doxygen_sig_fp aef65d455a736a92
 */
DsmlToolCallFormatter::~DsmlToolCallFormatter() = default;

/**
 * @brief       喂入一帧工具调用增量并返回还原文本
 *
 * @param[in]   {id} const QString& 工具调用 ID
 * @param[in]   {name} const QString& 工具名（可空）
 * @param[in]   {arguments_delta} const QString& 参数增量
 * @return      还原出的官方 DSML 文本片段
 * @doxygen_sig_fp 5f04eba9b699f181
 */
QString DsmlToolCallFormatter::feed(const QString &id, const QString &name, const QString &arguments_delta)
{
    DsmlCallState &call = m_impl->calls[id];
    if (call.name.isEmpty() && !name.isEmpty())
        call.name = name;
    QString out;
    if (!m_impl->container_opened && (!call.name.isEmpty() || !arguments_delta.isEmpty())) {
        m_impl->container_opened = true;
        out += QStringLiteral("\n\n<｜DSML｜ calls>\n");
    }
    if (!call.opened && !call.name.isEmpty()) {
        call.opened = true;
        out += QStringLiteral("<｜DSML｜ invoke name=\"%1\">\n").arg(call.name);
    }
    if (!arguments_delta.isEmpty())
        out += m_impl->feed_args(call, arguments_delta);
    return out;
}

/**
 * @brief       全部已开始工具调用闭合时返回容器闭标签
 *
 * @return      容器闭标签或空串
 * @doxygen_sig_fp 9a70381f8cb2f2f2
 */
QString DsmlToolCallFormatter::close_container()
{
    if (!m_impl->container_opened || m_impl->container_closed || m_impl->calls.isEmpty())
        return QString();
    for (const DsmlCallState &call : m_impl->calls) {
        if (!call.closed)
            return QString();
    }
    m_impl->container_closed = true;
    return QStringLiteral("</｜DSML｜ calls>");
}

/**
 * @brief       重置还原器，清空全部工具调用状态
 *
 * @return      none
 * @doxygen_sig_fp 332200a092f1a8c6
 */
void DsmlToolCallFormatter::reset()
{
    m_impl->calls.clear();
    m_impl->container_opened = false;
    m_impl->container_closed = false;
}
