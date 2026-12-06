#include "captain/classic_agy_story_dialogue.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace captain {
namespace {

// ---------------------------------------------------------------------------
// UTF-8 & Codepoint Classification Helpers
// ---------------------------------------------------------------------------

void append_utf8(char32_t cp, std::string& out) {
    if (cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
        throw std::invalid_argument("Invalid Unicode scalar value");
    }
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6u)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18u)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6u) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

bool decode_utf8_impl(std::string_view utf8, std::vector<char32_t>* out) {
    std::size_t i = 0;
    const std::size_t n = utf8.size();
    while (i < n) {
        const unsigned char b0 = static_cast<unsigned char>(utf8[i]);
        char32_t cp = 0;
        std::size_t extra = 0;
        if (b0 <= 0x7Fu) {
            cp = b0;
            extra = 0;
        } else if (b0 >= 0xC2u && b0 <= 0xDFu) {
            cp = b0 & 0x1Fu;
            extra = 1;
        } else if (b0 >= 0xE0u && b0 <= 0xEFu) {
            cp = b0 & 0x0Fu;
            extra = 2;
        } else if (b0 >= 0xF0u && b0 <= 0xF4u) {
            cp = b0 & 0x07u;
            extra = 3;
        } else {
            return false;
        }
        if (i + extra >= n) {
            return false;
        }
        for (std::size_t k = 1; k <= extra; ++k) {
            const unsigned char bk = static_cast<unsigned char>(utf8[i + k]);
            if ((bk & 0xC0u) != 0x80u) {
                return false;
            }
            if (k == 1) {
                if (b0 == 0xE0u && bk < 0xA0u) return false;
                if (b0 == 0xEDu && bk > 0x9Fu) return false; // UTF-16 surrogate
                if (b0 == 0xF0u && bk < 0x90u) return false;
                if (b0 == 0xF4u && bk > 0x8Fu) return false;
            }
            cp = (cp << 6u) | (bk & 0x3Fu);
        }
        if (out != nullptr) {
            out->push_back(cp);
        }
        i += 1u + extra;
    }
    return true;
}

bool is_transparent_mark(char32_t cp) noexcept {
    return (cp >= 0x0610u && cp <= 0x061Au) ||
           (cp >= 0x064Bu && cp <= 0x065Fu) ||
           cp == 0x0670u ||
           (cp >= 0x06D6u && cp <= 0x06DCu) ||
           (cp >= 0x06DFu && cp <= 0x06E4u) ||
           (cp >= 0x06E7u && cp <= 0x06E8u) ||
           (cp >= 0x06EAu && cp <= 0x06EDu) ||
           (cp >= 0x0300u && cp <= 0x036Fu) ||
           (cp >= 0xFE00u && cp <= 0xFE0Fu);
}

bool is_bidi_format_control(char32_t cp) noexcept {
    return cp == 0x200Eu || cp == 0x200Fu ||
           (cp >= 0x202Au && cp <= 0x202Eu) ||
           (cp >= 0x2066u && cp <= 0x2069u);
}

bool is_cjk_or_kana_scalar(char32_t cp) noexcept {
    return (cp >= 0x3000u && cp <= 0x30FFu) ||
           (cp >= 0x31F0u && cp <= 0x31FFu) ||
           (cp >= 0x3400u && cp <= 0x4DBFu) ||
           (cp >= 0x4E00u && cp <= 0x9FFFu) ||
           (cp >= 0xF900u && cp <= 0xFAFFu) ||
           (cp >= 0xFF01u && cp <= 0xFF60u);
}

bool is_cjk_line_start_kinsoku(char32_t cp) noexcept {
    switch (cp) {
    case 0x3001u: // 、
    case 0x3002u: // 。
    case 0x3009u: // 〉
    case 0x300Bu: // 》
    case 0x300Du: // 」
    case 0x300Fu: // 』
    case 0x3011u: // 】
    case 0xFF01u: // ！
    case 0xFF09u: // ）
    case 0xFF0Cu: // ，
    case 0xFF0Eu: // ．
    case 0xFF1Fu: // ？
        return true;
    default:
        return false;
    }
}

bool is_horizontal_space(char32_t cp) noexcept {
    return cp == U' ' || cp == U'\t' || cp == 0x00A0u || cp == 0x3000u;
}

// ---------------------------------------------------------------------------
// Arabic Contextual Shaping & Lam-Alef Ligatures
// ---------------------------------------------------------------------------

enum class JoinType : std::uint8_t {
    none = 0,
    transparent = 1,
    right = 2,
    dual = 3,
    join_causing = 4
};

struct ArabicShapeEntry {
    char32_t base = 0;
    JoinType join = JoinType::none;
    char32_t isolated = 0;
    char32_t final_form = 0;
    char32_t initial_form = 0;
    char32_t medial_form = 0;
};

constexpr ArabicShapeEntry kArabicTable[] = {
    {0x0621u, JoinType::none,  0xFE80u, 0xFE80u, 0xFE80u, 0xFE80u}, // ء
    {0x0622u, JoinType::right, 0xFE81u, 0xFE82u, 0xFE81u, 0xFE82u}, // آ
    {0x0623u, JoinType::right, 0xFE83u, 0xFE84u, 0xFE83u, 0xFE84u}, // أ
    {0x0624u, JoinType::right, 0xFE85u, 0xFE86u, 0xFE85u, 0xFE86u}, // ؤ
    {0x0625u, JoinType::right, 0xFE87u, 0xFE88u, 0xFE87u, 0xFE88u}, // إ
    {0x0626u, JoinType::dual,  0xFE89u, 0xFE8Au, 0xFE8Bu, 0xFE8Cu}, // ئ
    {0x0627u, JoinType::right, 0xFE8Du, 0xFE8Eu, 0xFE8Du, 0xFE8Eu}, // ا
    {0x0628u, JoinType::dual,  0xFE8Fu, 0xFE90u, 0xFE91u, 0xFE92u}, // ب
    {0x0629u, JoinType::right, 0xFE93u, 0xFE94u, 0xFE93u, 0xFE94u}, // ة
    {0x062Au, JoinType::dual,  0xFE95u, 0xFE96u, 0xFE97u, 0xFE98u}, // ت
    {0x062Bu, JoinType::dual,  0xFE99u, 0xFE9Au, 0xFE9Bu, 0xFE9Cu}, // ث
    {0x062Cu, JoinType::dual,  0xFE9Du, 0xFE9Eu, 0xFE9Fu, 0xFEA0u}, // ج
    {0x062Du, JoinType::dual,  0xFEA1u, 0xFEA2u, 0xFEA3u, 0xFEA4u}, // ح
    {0x062Eu, JoinType::dual,  0xFEA5u, 0xFEA6u, 0xFEA7u, 0xFEA8u}, // خ
    {0x062Fu, JoinType::right, 0xFEA9u, 0xFEAAu, 0xFEA9u, 0xFEAAu}, // د
    {0x0630u, JoinType::right, 0xFEABu, 0xFEACu, 0xFEABu, 0xFEACu}, // ذ
    {0x0631u, JoinType::right, 0xFEADu, 0xFEAEu, 0xFEADu, 0xFEAEu}, // ر
    {0x0632u, JoinType::right, 0xFEAFu, 0xFEB0u, 0xFEAFu, 0xFEB0u}, // ز
    {0x0633u, JoinType::dual,  0xFEB1u, 0xFEB2u, 0xFEB3u, 0xFEB4u}, // س
    {0x0634u, JoinType::dual,  0xFEB5u, 0xFEB6u, 0xFEB7u, 0xFEB8u}, // ش
    {0x0635u, JoinType::dual,  0xFEB9u, 0xFEBAu, 0xFEBBu, 0xFEBCu}, // ص
    {0x0636u, JoinType::dual,  0xFEBDu, 0xFEBEu, 0xFEBFu, 0xFEC0u}, // ض
    {0x0637u, JoinType::dual,  0xFEC1u, 0xFEC2u, 0xFEC3u, 0xFEC4u}, // ط
    {0x0638u, JoinType::dual,  0xFEC5u, 0xFEC6u, 0xFEC7u, 0xFEC8u}, // ظ
    {0x0639u, JoinType::dual,  0xFEC9u, 0xFECAu, 0xFECBu, 0xFECCu}, // ع
    {0x063Au, JoinType::dual,  0xFECDu, 0xFECEu, 0xFECFu, 0xFED0u}, // غ
    {0x0640u, JoinType::join_causing, 0x0640u, 0x0640u, 0x0640u, 0x0640u}, // ـ
    {0x0641u, JoinType::dual,  0xFED1u, 0xFED2u, 0xFED3u, 0xFED4u}, // ف
    {0x0642u, JoinType::dual,  0xFED5u, 0xFED6u, 0xFED7u, 0xFED8u}, // ق
    {0x0643u, JoinType::dual,  0xFED9u, 0xFEDAu, 0xFEDBu, 0xFEDCu}, // ك
    {0x0644u, JoinType::dual,  0xFEDDu, 0xFEDEu, 0xFEDFu, 0xFEE0u}, // ل
    {0x0645u, JoinType::dual,  0xFEE1u, 0xFEE2u, 0xFEE3u, 0xFEE4u}, // م
    {0x0646u, JoinType::dual,  0xFEE5u, 0xFEE6u, 0xFEE7u, 0xFEE8u}, // ن
    {0x0647u, JoinType::dual,  0xFEE9u, 0xFEEAu, 0xFEEBu, 0xFEECu}, // ه
    {0x0648u, JoinType::right, 0xFEEDu, 0xFEEEu, 0xFEEDu, 0xFEEEu}, // و
    {0x0649u, JoinType::right, 0xFEEFu, 0xFEF0u, 0xFEEFu, 0xFEF0u}, // ى
    {0x064Au, JoinType::dual,  0xFEF1u, 0xFEF2u, 0xFEF3u, 0xFEF4u}, // ي
    {0x0671u, JoinType::right, 0xFB50u, 0xFB51u, 0xFB50u, 0xFB51u}, // ٱ
    {0x067Eu, JoinType::dual,  0xFB56u, 0xFB57u, 0xFB58u, 0xFB59u}, // پ
    {0x0686u, JoinType::dual,  0xFB7Au, 0xFB7Bu, 0xFB7Cu, 0xFB7Du}, // چ
    {0x0698u, JoinType::right, 0xFB8Au, 0xFB8Bu, 0xFB8Au, 0xFB8Bu}, // ژ
    {0x06A4u, JoinType::dual,  0xFB6Au, 0xFB6Bu, 0xFB6Cu, 0xFB6Du}, // ڤ
    {0x06AFu, JoinType::dual,  0xFB92u, 0xFB93u, 0xFB94u, 0xFB95u}, // گ
    {0x06CCu, JoinType::dual,  0xFBFCu, 0xFBFDu, 0xFBFEu, 0xFBFFu}, // ی
};

const ArabicShapeEntry* lookup_arabic_entry(char32_t cp) noexcept {
    for (const auto& entry : kArabicTable) {
        if (entry.base == cp) {
            return &entry;
        }
    }
    return nullptr;
}

bool lam_alef_ligature(char32_t alef_cp, char32_t& iso_out, char32_t& fin_out) noexcept {
    switch (alef_cp) {
    case 0x0622u: // آ
        iso_out = 0xFEF5u;
        fin_out = 0xFEF6u;
        return true;
    case 0x0623u: // أ
        iso_out = 0xFEF7u;
        fin_out = 0xFEF8u;
        return true;
    case 0x0625u: // إ
        iso_out = 0xFEF9u;
        fin_out = 0xFEFAu;
        return true;
    case 0x0627u: // ا
        iso_out = 0xFEFBu;
        fin_out = 0xFEFCu;
        return true;
    default:
        return false;
    }
}

struct ShapingUnit {
    char32_t raw = 0;
    JoinType join = JoinType::none;
    char32_t isolated = 0;
    char32_t final_form = 0;
    char32_t initial_form = 0;
    char32_t medial_form = 0;
};

std::vector<char32_t> shape_arabic_scalars(const std::vector<char32_t>& input) {
    std::vector<ShapingUnit> units;
    units.reserve(input.size());

    for (std::size_t i = 0; i < input.size(); ++i) {
        const char32_t cp = input[i];
        if (cp == 0x0644u) { // LAM: inspect next non-transparent scalar for mandatory Lam-Alef ligature.
            std::size_t j = i + 1;
            while (j < input.size() && is_transparent_mark(input[j])) {
                ++j;
            }
            char32_t lig_iso = 0;
            char32_t lig_fin = 0;
            if (j < input.size() && lam_alef_ligature(input[j], lig_iso, lig_fin)) {
                ShapingUnit lig{};
                lig.raw = lig_iso;
                lig.join = JoinType::right;
                lig.isolated = lig_iso;
                lig.final_form = lig_fin;
                lig.initial_form = lig_iso;
                lig.medial_form = lig_fin;
                units.push_back(lig);
                for (std::size_t k = i + 1; k < j; ++k) {
                    units.push_back(ShapingUnit{input[k], JoinType::transparent, input[k], input[k], input[k], input[k]});
                }
                i = j;
                continue;
            }
        }
        if (is_transparent_mark(cp)) {
            units.push_back(ShapingUnit{cp, JoinType::transparent, cp, cp, cp, cp});
        } else if (const auto* entry = lookup_arabic_entry(cp)) {
            units.push_back(ShapingUnit{
                cp, entry->join, entry->isolated, entry->final_form, entry->initial_form, entry->medial_form});
        } else {
            units.push_back(ShapingUnit{cp, JoinType::none, cp, cp, cp, cp});
        }
    }

    std::vector<char32_t> output;
    output.reserve(units.size());
    for (std::size_t i = 0; i < units.size(); ++i) {
        const auto& cur = units[i];
        if (cur.join == JoinType::transparent || cur.join == JoinType::none || cur.join == JoinType::join_causing) {
            output.push_back(cur.raw);
            continue;
        }
        JoinType prev_join = JoinType::none;
        for (std::size_t p = i; p-- > 0;) {
            if (units[p].join != JoinType::transparent) {
                prev_join = units[p].join;
                break;
            }
        }
        JoinType next_join = JoinType::none;
        for (std::size_t q = i + 1; q < units.size(); ++q) {
            if (units[q].join != JoinType::transparent) {
                next_join = units[q].join;
                break;
            }
        }
        const bool links_prev = (prev_join == JoinType::dual || prev_join == JoinType::join_causing);
        const bool links_next = (next_join == JoinType::right || next_join == JoinType::dual || next_join == JoinType::join_causing);

        if (cur.join == JoinType::right) {
            output.push_back(links_prev ? cur.final_form : cur.isolated);
        } else { // dual
            if (links_prev && links_next) {
                output.push_back(cur.medial_form);
            } else if (links_prev) {
                output.push_back(cur.final_form);
            } else if (links_next) {
                output.push_back(cur.initial_form);
            } else {
                output.push_back(cur.isolated);
            }
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// Bidirectional (UAX #9 Subset) Visual Reordering
// ---------------------------------------------------------------------------

enum class BidiType : std::uint8_t {
    L = 0,
    R = 1,
    AL = 2,
    EN = 3,
    AN = 4,
    ES = 5,
    CS = 6,
    ET = 7,
    WS = 8,
    NSM = 9,
    ON = 10
};

BidiType classify_bidi(char32_t cp) noexcept {
    if (is_transparent_mark(cp)) return BidiType::NSM;
    if (cp == 0x200Eu) return BidiType::L;
    if (cp == 0x200Fu) return BidiType::R;
    if (is_horizontal_space(cp)) return BidiType::WS;
    if (cp >= U'0' && cp <= U'9') return BidiType::EN;
    if (cp >= 0xFF10u && cp <= 0xFF19u) return BidiType::EN;
    if ((cp >= 0x0660u && cp <= 0x0669u) || (cp >= 0x06F0u && cp <= 0x06F9u)) return BidiType::AN;
    if (cp == U'+' || cp == U'-') return BidiType::ES;
    if (cp == U',' || cp == U'.' || cp == U':' || cp == U'/' || cp == 0x060Cu) return BidiType::CS;
    if (cp == U'%' || cp == U'$' || cp == U'#' || cp == 0x066Au) return BidiType::ET;
    if (cp == 0x061Bu || cp == 0x061Fu) return BidiType::ON;

    if ((cp >= 0x0590u && cp <= 0x05FFu) ||
        (cp >= 0x0600u && cp <= 0x06FFu) ||
        (cp >= 0x0750u && cp <= 0x077Fu) ||
        (cp >= 0x08A0u && cp <= 0x08FFu) ||
        (cp >= 0xFB50u && cp <= 0xFDFFu) ||
        (cp >= 0xFE70u && cp <= 0xFEFCu)) {
        return BidiType::AL;
    }

    if ((cp >= U'A' && cp <= U'Z') ||
        (cp >= U'a' && cp <= U'z') ||
        (cp >= 0x00C0u && cp <= 0x02AFu) ||
        (cp >= 0x0370u && cp <= 0x052Fu) ||
        is_cjk_or_kana_scalar(cp)) {
        return BidiType::L;
    }

    return BidiType::ON;
}

char32_t mirror_bidi_char(char32_t cp) noexcept {
    switch (cp) {
    case U'(': return U')';
    case U')': return U'(';
    case U'[': return U']';
    case U']': return U'[';
    case U'{': return U'}';
    case U'}': return U'{';
    case U'<': return U'>';
    case U'>': return U'<';
    case 0x00ABu: return 0x00BBu;
    case 0x00BBu: return 0x00ABu;
    case 0x2039u: return 0x203Au;
    case 0x203Au: return 0x2039u;
    default: return cp;
    }
}

char32_t matching_close_bracket(char32_t open_cp) noexcept {
    switch (open_cp) {
    case U'(': return U')';
    case U'[': return U']';
    case U'{': return U'}';
    case 0x00ABu: return 0x00BBu;
    default: return 0;
    }
}

bool is_close_bracket(char32_t cp) noexcept {
    return cp == U')' || cp == U']' || cp == U'}' || cp == 0x00BBu;
}

struct VisualCluster {
    std::vector<char32_t> scalars{};
    BidiType orig_type = BidiType::ON;
    BidiType resolved_type = BidiType::ON;
    std::uint8_t level = 0;
};

std::vector<VisualCluster> build_clusters(const std::vector<char32_t>& scalars) {
    std::vector<VisualCluster> clusters;
    clusters.reserve(scalars.size());
    for (const char32_t cp : scalars) {
        if (is_transparent_mark(cp) && !clusters.empty()) {
            clusters.back().scalars.push_back(cp);
        } else {
            VisualCluster c{};
            c.scalars.push_back(cp);
            c.orig_type = classify_bidi(cp);
            c.resolved_type = c.orig_type;
            clusters.push_back(std::move(c));
        }
    }
    return clusters;
}

std::vector<char32_t> reorder_bidi_clusters(const std::vector<char32_t>& shaped_scalars, bool base_rtl) {
    auto clusters = build_clusters(shaped_scalars);
    if (clusters.empty()) {
        return {};
    }

    const BidiType base_strong = base_rtl ? BidiType::R : BidiType::L;
    const std::uint8_t base_level = base_rtl ? 1u : 0u;
    const std::size_t n = clusters.size();

    // W1: leading/standalone NSM -> base direction.
    for (std::size_t i = 0; i < n; ++i) {
        if (clusters[i].resolved_type == BidiType::NSM) {
            clusters[i].resolved_type = (i > 0) ? clusters[i - 1].resolved_type : base_strong;
        }
    }

    // W4: single ES/CS between matching ENs or single CS between matching ANs.
    for (std::size_t i = 1; i + 1 < n; ++i) {
        const auto cur = clusters[i].resolved_type;
        const auto prev = clusters[i - 1].resolved_type;
        const auto next = clusters[i + 1].resolved_type;
        if ((cur == BidiType::ES || cur == BidiType::CS) && prev == BidiType::EN && next == BidiType::EN) {
            clusters[i].resolved_type = BidiType::EN;
        } else if (cur == BidiType::CS && prev == BidiType::AN && next == BidiType::AN) {
            clusters[i].resolved_type = BidiType::AN;
        }
    }

    // W5: ET sequences adjacent to EN become EN.
    for (std::size_t i = 0; i < n; ++i) {
        if (clusters[i].resolved_type == BidiType::ET) {
            std::size_t j = i;
            while (j < n && clusters[j].resolved_type == BidiType::ET) {
                ++j;
            }
            const bool prev_en = (i > 0 && clusters[i - 1].resolved_type == BidiType::EN);
            const bool next_en = (j < n && clusters[j].resolved_type == BidiType::EN);
            if (prev_en || next_en) {
                for (std::size_t k = i; k < j; ++k) {
                    clusters[k].resolved_type = BidiType::EN;
                }
            }
            i = j;
        }
    }

    // W6: remaining separators/terminators become ON.
    for (auto& c : clusters) {
        if (c.resolved_type == BidiType::ES || c.resolved_type == BidiType::CS || c.resolved_type == BidiType::ET) {
            c.resolved_type = BidiType::ON;
        }
    }

    // N0 (paired brackets): resolve matched pairs consistently against interior/context strong direction.
    struct BracketEntry {
        std::size_t index = 0;
        char32_t expected_close = 0;
    };
    std::vector<BracketEntry> stack;
    for (std::size_t i = 0; i < n; ++i) {
        const char32_t cp = clusters[i].scalars.front();
        if (const char32_t close = matching_close_bracket(cp); close != 0) {
            stack.push_back(BracketEntry{i, close});
        } else if (is_close_bracket(cp)) {
            for (std::size_t s = stack.size(); s-- > 0;) {
                if (stack[s].expected_close == cp) {
                    const std::size_t open_idx = stack[s].index;
                    stack.resize(s);
                    bool has_base = false;
                    bool has_opposite = false;
                    for (std::size_t k = open_idx + 1; k < i; ++k) {
                        const auto t = clusters[k].resolved_type;
                        const bool is_r = (t == BidiType::R || t == BidiType::AL);
                        const bool is_l = (t == BidiType::L);
                        if ((base_rtl && is_r) || (!base_rtl && is_l)) has_base = true;
                        if ((base_rtl && is_l) || (!base_rtl && is_r)) has_opposite = true;
                    }
                    if (has_base) {
                        clusters[open_idx].resolved_type = base_strong;
                        clusters[i].resolved_type = base_strong;
                    } else if (has_opposite) {
                        const auto opp = base_rtl ? BidiType::L : BidiType::R;
                        BidiType context_dir = base_strong;
                        for (std::size_t p = open_idx; p-- > 0;) {
                            const auto pt = clusters[p].resolved_type;
                            if (pt == BidiType::L) { context_dir = BidiType::L; break; }
                            if (pt == BidiType::R || pt == BidiType::AL) { context_dir = BidiType::R; break; }
                        }
                        const auto chosen = (context_dir == opp) ? opp : base_strong;
                        clusters[open_idx].resolved_type = chosen;
                        clusters[i].resolved_type = chosen;
                    } else {
                        // Neutral-only/numeric interior: keep brackets in base direction unless inside an L run.
                        bool left_is_l = false;
                        for (std::size_t p = open_idx; p-- > 0;) {
                            const auto pt = clusters[p].resolved_type;
                            if (pt == BidiType::L) { left_is_l = true; break; }
                            if (pt == BidiType::R || pt == BidiType::AL) { break; }
                        }
                        const auto chosen = (!base_rtl || left_is_l) ? BidiType::L : BidiType::R;
                        if (chosen == BidiType::L && base_rtl) {
                            bool right_is_l = false;
                            for (std::size_t q = i + 1; q < n; ++q) {
                                const auto qt = clusters[q].resolved_type;
                                if (qt == BidiType::L) { right_is_l = true; break; }
                                if (qt == BidiType::R || qt == BidiType::AL) { break; }
                            }
                            if (right_is_l) {
                                clusters[open_idx].resolved_type = BidiType::L;
                                clusters[i].resolved_type = BidiType::L;
                            } else {
                                clusters[open_idx].resolved_type = base_strong;
                                clusters[i].resolved_type = base_strong;
                            }
                        } else {
                            clusters[open_idx].resolved_type = chosen;
                            clusters[i].resolved_type = chosen;
                        }
                    }
                    break;
                }
            }
        }
    }

    // N1 & N2: resolve remaining WS / ON neutrals.
    auto is_neutral = [](BidiType t) noexcept {
        return t == BidiType::WS || t == BidiType::ON;
    };
    for (std::size_t i = 0; i < n; ++i) {
        if (!is_neutral(clusters[i].resolved_type)) {
            continue;
        }
        std::size_t j = i;
        while (j < n && is_neutral(clusters[j].resolved_type)) {
            ++j;
        }
        const BidiType left_t = (i > 0) ? clusters[i - 1].resolved_type : base_strong;
        const BidiType right_t = (j < n) ? clusters[j].resolved_type : base_strong;

        auto strong_side = [](BidiType t) noexcept -> BidiType {
            if (t == BidiType::AL || t == BidiType::R) return BidiType::R;
            if (t == BidiType::L) return BidiType::L;
            return t; // EN or AN
        };
        const auto ls = strong_side(left_t);
        const auto rs = strong_side(right_t);

        BidiType resolved_neutral = base_strong;
        if (ls == BidiType::L && rs == BidiType::L) {
            resolved_neutral = BidiType::L;
        } else if (ls == BidiType::R && rs == BidiType::R) {
            resolved_neutral = BidiType::R;
        } else if ((ls == BidiType::L && rs == BidiType::EN) ||
                   (ls == BidiType::EN && rs == BidiType::L)) {
            // Keep mixed English+number tokens like "Tsubasa 113" contiguous LTR inside Arabic.
            resolved_neutral = BidiType::L;
        } else {
            resolved_neutral = base_strong;
        }
        for (std::size_t k = i; k < j; ++k) {
            clusters[k].resolved_type = resolved_neutral;
        }
        i = j;
    }

    // I1 & I2: assign embedding levels.
    std::uint8_t max_level = base_level;
    for (auto& c : clusters) {
        const auto t = c.resolved_type;
        if (base_level == 0u) {
            c.level = (t == BidiType::R || t == BidiType::AL) ? 1u : 0u;
        } else {
            c.level = (t == BidiType::R || t == BidiType::AL) ? 1u : 2u;
        }
        max_level = std::max(max_level, c.level);
    }

    // L4: mirror brackets that landed on an odd (RTL) level.
    for (auto& c : clusters) {
        if ((c.level % 2u) == 1u && !c.scalars.empty()) {
            c.scalars[0] = mirror_bidi_char(c.scalars[0]);
        }
    }

    // Strip invisible BiDi control markers before visual reordering so bitmap/tile renderers receive clean glyphs.
    std::vector<VisualCluster> visible;
    visible.reserve(clusters.size());
    for (auto& c : clusters) {
        if (c.scalars.size() == 1 && is_bidi_format_control(c.scalars[0])) {
            continue;
        }
        visible.push_back(std::move(c));
    }

    // L2: reverse contiguous runs from highest level down to 1.
    for (std::uint8_t lvl = max_level; lvl >= 1u; --lvl) {
        std::size_t idx = 0;
        while (idx < visible.size()) {
            if (visible[idx].level >= lvl) {
                std::size_t end = idx;
                while (end < visible.size() && visible[end].level >= lvl) {
                    ++end;
                }
                std::reverse(visible.begin() + static_cast<std::ptrdiff_t>(idx),
                             visible.begin() + static_cast<std::ptrdiff_t>(end));
                idx = end;
            } else {
                ++idx;
            }
        }
    }

    std::vector<char32_t> out;
    out.reserve(shaped_scalars.size());
    for (const auto& c : visible) {
        out.insert(out.end(), c.scalars.begin(), c.scalars.end());
    }
    return out;
}

// ---------------------------------------------------------------------------
// Word Wrapping & Grapheme Column Measurement
// ---------------------------------------------------------------------------

struct LogicalCluster {
    std::vector<char32_t> scalars{};
    std::size_t columns = 0;
    bool is_space = false;
    bool is_cjk = false;
    bool is_invisible = false;
};

std::size_t scalar_column_width(char32_t cp, bool double_width_cjk) noexcept {
    if (is_transparent_mark(cp) || is_bidi_format_control(cp)) {
        return 0;
    }
    if (double_width_cjk && is_cjk_or_kana_scalar(cp)) {
        return 2;
    }
    return 1;
}

// Counts display columns of a scalar range after Arabic Lam-Alef collapsing (when rtl).
std::size_t count_shaped_columns(const std::vector<char32_t>& scalars, bool rtl, bool double_width_cjk) {
    const auto& effective = rtl ? shape_arabic_scalars(scalars) : scalars;
    std::size_t cols = 0;
    for (const char32_t cp : effective) {
        cols += scalar_column_width(cp, double_width_cjk);
    }
    return cols;
}

std::vector<LogicalCluster> split_logical_clusters(const std::vector<char32_t>& scalars, bool double_width_cjk) {
    std::vector<LogicalCluster> clusters;
    clusters.reserve(scalars.size());
    for (const char32_t cp : scalars) {
        if (is_transparent_mark(cp) && !clusters.empty()) {
            clusters.back().scalars.push_back(cp);
        } else {
            LogicalCluster c{};
            c.scalars.push_back(cp);
            c.is_space = is_horizontal_space(cp);
            c.is_cjk = is_cjk_or_kana_scalar(cp);
            c.is_invisible = is_bidi_format_control(cp) || is_transparent_mark(cp);
            c.columns = scalar_column_width(cp, double_width_cjk);
            clusters.push_back(std::move(c));
        }
    }
    return clusters;
}

std::vector<char32_t> flatten_clusters(const std::vector<LogicalCluster>& clusters, std::size_t begin, std::size_t end) {
    std::vector<char32_t> out;
    for (std::size_t i = begin; i < end; ++i) {
        out.insert(out.end(), clusters[i].scalars.begin(), clusters[i].scalars.end());
    }
    return out;
}

ClassicDialogueWrappedLine build_wrapped_line(
    const std::vector<char32_t>& line_scalars,
    bool rtl,
    bool double_width_cjk) {
    ClassicDialogueWrappedLine out{};
    out.right_to_left = rtl;
    out.logical_text = encode_utf8_scalars(line_scalars);

    const std::vector<char32_t> shaped = rtl ? shape_arabic_scalars(line_scalars) : line_scalars;
    out.shaped_logical_text = encode_utf8_scalars(shaped);

    const auto visual = reorder_bidi_clusters(shaped, rtl);
    out.visual_text = encode_utf8_scalars(visual);

    const auto shaped_clusters = split_logical_clusters(shaped, double_width_cjk);
    for (const auto& c : shaped_clusters) {
        if (!c.is_invisible) {
            ++out.glyph_count;
            out.display_columns += c.columns;
        }
    }
    return out;
}

std::vector<ClassicDialogueWrappedLine> wrap_paragraph_scalars(
    const std::vector<char32_t>& paragraph,
    bool rtl,
    const ClassicDialogueLayoutConfig& layout) {
    if (paragraph.empty()) {
        return {build_wrapped_line({}, rtl, layout.double_width_cjk)};
    }
    const auto clusters = split_logical_clusters(paragraph, layout.double_width_cjk);
    const std::size_t max_cols = std::max<std::size_t>(1u, layout.max_columns);

    std::vector<ClassicDialogueWrappedLine> lines;
    std::size_t idx = 0;
    const std::size_t n = clusters.size();

    while (idx < n) {
        // Skip leading whitespace on wrapped continuation lines only if line wasn't explicitly empty.
        while (idx < n && clusters[idx].is_space && !lines.empty()) {
            ++idx;
        }
        if (idx >= n) {
            break;
        }

        // Tokenize greedily onto the current line.
        std::size_t line_start = idx;
        std::size_t line_end = idx;
        std::size_t last_break_end = idx;
        std::size_t cur_cols = 0;

        while (idx < n) {
            // Find end of next atomic token (either whitespace run, single CJK unit, or non-space/non-CJK word).
            std::size_t tok_end = idx + 1;
            if (clusters[idx].is_space) {
                while (tok_end < n && clusters[tok_end].is_space) {
                    ++tok_end;
                }
            } else if (clusters[idx].is_cjk) {
                // Keep trailing kinsoku punctuation attached if feasible.
                while (tok_end < n && is_cjk_line_start_kinsoku(clusters[tok_end].scalars.front())) {
                    ++tok_end;
                }
            } else {
                while (tok_end < n && !clusters[tok_end].is_space && !clusters[tok_end].is_cjk) {
                    ++tok_end;
                }
            }

            const auto slice_scalars = flatten_clusters(clusters, line_start, tok_end);
            const std::size_t new_cols = count_shaped_columns(slice_scalars, rtl, layout.double_width_cjk);
            if (new_cols <= max_cols) {
                line_end = tok_end;
                cur_cols = new_cols;
                if (clusters[idx].is_space || clusters[idx].is_cjk) {
                    last_break_end = tok_end;
                }
                idx = tok_end;
                continue;
            }

            // Does not fit on current line.
            if (line_end > line_start) {
                if (clusters[idx].is_space) {
                    // Consume trailing spaces cleanly onto break boundary and advance.
                    idx = tok_end;
                } else if (last_break_end > line_start && clusters[line_end - 1].is_space) {
                    // Already ended cleanly on space.
                }
                break;
            }

            // Single token exceeds max_cols: hard-split cluster by cluster to uphold column ceiling.
            std::size_t split_end = line_start + 1;
            while (split_end < tok_end) {
                const auto candidate = flatten_clusters(clusters, line_start, split_end + 1);
                if (count_shaped_columns(candidate, rtl, layout.double_width_cjk) > max_cols) {
                    break;
                }
                ++split_end;
            }
            line_end = split_end;
            idx = split_end;
            break;
        }

        // Trim trailing whitespace from wrapped line (keep explicit whitespace-only line non-empty if needed).
        std::size_t trimmed_end = line_end;
        while (trimmed_end > line_start && clusters[trimmed_end - 1].is_space) {
            --trimmed_end;
        }
        const auto final_scalars = flatten_clusters(clusters, line_start, trimmed_end);
        lines.push_back(build_wrapped_line(final_scalars, rtl, layout.double_width_cjk));
        (void)cur_cols;
    }

    if (lines.empty()) {
        lines.push_back(build_wrapped_line({}, rtl, layout.double_width_cjk));
    }
    return lines;
}

// ---------------------------------------------------------------------------
// Minimal Strict RFC-8259 JSON Parser & Serializer
// ---------------------------------------------------------------------------

struct JsonValue {
    enum class Kind : std::uint8_t {
        null_val,
        bool_val,
        int_val,
        string_val,
        array_val,
        object_val
    };
    Kind kind = Kind::null_val;
    bool bool_data = false;
    std::int64_t int_data = 0;
    std::string string_data{};
    std::vector<JsonValue> array_data{};
    std::vector<std::pair<std::string, JsonValue>> object_data{};

    const JsonValue* find(std::string_view key) const noexcept {
        if (kind != Kind::object_val) return nullptr;
        for (const auto& kv : object_data) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }
};

class JsonParser {
public:
    explicit JsonParser(std::string_view src) : src_(src) {}

    JsonValue parse_root() {
        skip_ws();
        JsonValue val = parse_value(0);
        skip_ws();
        if (pos_ != src_.size()) {
            throw std::invalid_argument("Trailing characters after JSON document");
        }
        return val;
    }

private:
    static constexpr int kMaxDepth = 32;

    void skip_ws() noexcept {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    char peek() const {
        if (pos_ >= src_.size()) {
            throw std::invalid_argument("Unexpected end of JSON input");
        }
        return src_[pos_];
    }

    char take() {
        const char c = peek();
        ++pos_;
        return c;
    }

    void expect_literal(std::string_view lit) {
        if (src_.substr(pos_, lit.size()) != lit) {
            throw std::invalid_argument("Invalid JSON literal");
        }
        pos_ += lit.size();
    }

    std::uint32_t parse_hex4() {
        if (pos_ + 4 > src_.size()) {
            throw std::invalid_argument("Truncated JSON unicode escape");
        }
        std::uint32_t val = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = src_[pos_++];
            val <<= 4u;
            if (c >= '0' && c <= '9') val |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') val |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= static_cast<std::uint32_t>(c - 'A' + 10);
            else throw std::invalid_argument("Invalid hex digit in JSON unicode escape");
        }
        return val;
    }

    std::string parse_string() {
        if (take() != '"') {
            throw std::invalid_argument("Expected JSON string");
        }
        std::string out;
        while (true) {
            const char ch = take();
            if (ch == '"') {
                break;
            }
            const unsigned char uch = static_cast<unsigned char>(ch);
            if (uch < 0x20u) {
                throw std::invalid_argument("Unescaped control character in JSON string");
            }
            if (ch != '\\') {
                out.push_back(ch);
                continue;
            }
            const char esc = take();
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                const std::uint32_t u1 = parse_hex4();
                char32_t cp = u1;
                if (u1 >= 0xD800u && u1 <= 0xDBFFu) {
                    if (pos_ + 2 > src_.size() || src_[pos_] != '\\' || src_[pos_ + 1] != 'u') {
                        throw std::invalid_argument("Unpaired high surrogate in JSON string");
                    }
                    pos_ += 2;
                    const std::uint32_t u2 = parse_hex4();
                    if (u2 < 0xDC00u || u2 > 0xDFFFu) {
                        throw std::invalid_argument("Invalid low surrogate in JSON string");
                    }
                    cp = 0x10000u + (((u1 - 0xD800u) << 10u) | (u2 - 0xDC00u));
                } else if (u1 >= 0xDC00u && u1 <= 0xDFFFu) {
                    throw std::invalid_argument("Unexpected low surrogate in JSON string");
                }
                append_utf8(cp, out);
                break;
            }
            default:
                throw std::invalid_argument("Invalid escape sequence in JSON string");
            }
        }
        if (!is_valid_utf8(out)) {
            throw std::invalid_argument("Invalid UTF-8 in JSON string");
        }
        return out;
    }

    std::int64_t parse_integer() {
        const std::size_t start = pos_;
        bool neg = false;
        if (src_[pos_] == '-') {
            neg = true;
            ++pos_;
        }
        if (pos_ >= src_.size() || src_[pos_] < '0' || src_[pos_] > '9') {
            throw std::invalid_argument("Invalid JSON number");
        }
        if (src_[pos_] == '0') {
            ++pos_;
            if (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                throw std::invalid_argument("Leading zero in JSON number");
            }
        } else {
            while (pos_ < src_.size() && src_[pos_] >= '0' && src_[pos_] <= '9') {
                ++pos_;
            }
        }
        if (pos_ < src_.size() && (src_[pos_] == '.' || src_[pos_] == 'e' || src_[pos_] == 'E')) {
            throw std::invalid_argument("Unexpected floating-point value where integer was required");
        }
        std::int64_t acc = 0;
        for (std::size_t i = start + (neg ? 1u : 0u); i < pos_; ++i) {
            const int d = src_[i] - '0';
            if (acc > (std::numeric_limits<std::int64_t>::max() - d) / 10) {
                throw std::invalid_argument("Integer overflow in JSON number");
            }
            acc = acc * 10 + d;
        }
        return neg ? -acc : acc;
    }

    JsonValue parse_value(int depth) {
        if (depth > kMaxDepth) {
            throw std::invalid_argument("JSON nesting exceeds depth limit");
        }
        skip_ws();
        const char c = peek();
        if (c == '"') {
            JsonValue v;
            v.kind = JsonValue::Kind::string_val;
            v.string_data = parse_string();
            return v;
        }
        if (c == '{') {
            take();
            JsonValue v;
            v.kind = JsonValue::Kind::object_val;
            skip_ws();
            if (peek() == '}') {
                take();
                return v;
            }
            while (true) {
                skip_ws();
                std::string key = parse_string();
                skip_ws();
                if (take() != ':') {
                    throw std::invalid_argument("Expected ':' in JSON object");
                }
                JsonValue val = parse_value(depth + 1);
                for (const auto& existing : v.object_data) {
                    if (existing.first == key) {
                        throw std::invalid_argument("Duplicate JSON key: " + key);
                    }
                }
                v.object_data.emplace_back(std::move(key), std::move(val));
                skip_ws();
                const char sep = take();
                if (sep == '}') break;
                if (sep != ',') throw std::invalid_argument("Expected ',' or '}' in JSON object");
            }
            return v;
        }
        if (c == '[') {
            take();
            JsonValue v;
            v.kind = JsonValue::Kind::array_val;
            skip_ws();
            if (peek() == ']') {
                take();
                return v;
            }
            while (true) {
                v.array_data.push_back(parse_value(depth + 1));
                skip_ws();
                const char sep = take();
                if (sep == ']') break;
                if (sep != ',') throw std::invalid_argument("Expected ',' or ']' in JSON array");
            }
            return v;
        }
        if (c == 't') {
            expect_literal("true");
            JsonValue v;
            v.kind = JsonValue::Kind::bool_val;
            v.bool_data = true;
            return v;
        }
        if (c == 'f') {
            expect_literal("false");
            JsonValue v;
            v.kind = JsonValue::Kind::bool_val;
            v.bool_data = false;
            return v;
        }
        if (c == 'n') {
            expect_literal("null");
            return JsonValue{};
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            JsonValue v;
            v.kind = JsonValue::Kind::int_val;
            v.int_data = parse_integer();
            return v;
        }
        throw std::invalid_argument("Unexpected token in JSON input");
    }

    std::string_view src_;
    std::size_t pos_ = 0;
};

void append_json_string(std::string_view text, std::string& out) {
    out.push_back('"');
    for (const char ch : text) {
        const unsigned char u = static_cast<unsigned char>(ch);
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (u < 0x20u) {
                char buf[7];
                static constexpr char kHex[] = "0123456789abcdef";
                buf[0] = '\\';
                buf[1] = 'u';
                buf[2] = '0';
                buf[3] = '0';
                buf[4] = kHex[(u >> 4u) & 0xFu];
                buf[5] = kHex[u & 0xFu];
                buf[6] = '\0';
                out += buf;
            } else {
                out.push_back(ch);
            }
            break;
        }
    }
    out.push_back('"');
}

std::string require_str(const JsonValue& obj, std::string_view key, const char* context) {
    const auto* v = obj.find(key);
    if (!v || v->kind != JsonValue::Kind::string_val) {
        throw std::invalid_argument(std::string("Missing or invalid string field '") + std::string(key) + "' in " + context);
    }
    return v->string_data;
}

std::string optional_str(const JsonValue& obj, std::string_view key, std::string_view def = "") {
    const auto* v = obj.find(key);
    if (!v) return std::string(def);
    if (v->kind != JsonValue::Kind::string_val) {
        throw std::invalid_argument(std::string("Expected string field '") + std::string(key) + "'");
    }
    return v->string_data;
}

bool optional_bool(const JsonValue& obj, std::string_view key, bool def) {
    const auto* v = obj.find(key);
    if (!v) return def;
    if (v->kind != JsonValue::Kind::bool_val) {
        throw std::invalid_argument(std::string("Expected boolean field '") + std::string(key) + "'");
    }
    return v->bool_data;
}

std::int64_t optional_int(const JsonValue& obj, std::string_view key, std::int64_t def) {
    const auto* v = obj.find(key);
    if (!v) return def;
    if (v->kind != JsonValue::Kind::int_val) {
        throw std::invalid_argument(std::string("Expected integer field '") + std::string(key) + "'");
    }
    return v->int_data;
}

ClassicTrilingualText parse_trilingual(const JsonValue& obj, std::string_view key, bool required) {
    const auto* v = obj.find(key);
    if (!v) {
        if (required) {
            throw std::invalid_argument(std::string("Missing trilingual object '") + std::string(key) + "'");
        }
        return {};
    }
    if (v->kind != JsonValue::Kind::object_val) {
        throw std::invalid_argument(std::string("Expected object for '") + std::string(key) + "'");
    }
    ClassicTrilingualText t;
    t.en = optional_str(*v, "en");
    t.ar = optional_str(*v, "ar");
    t.ja = optional_str(*v, "ja");
    return t;
}

ClassicPortraitSpec parse_portrait(const JsonValue& obj, std::string_view key) {
    const auto* v = obj.find(key);
    if (!v) return {};
    if (v->kind != JsonValue::Kind::object_val) {
        throw std::invalid_argument(std::string("Expected portrait object '") + std::string(key) + "'");
    }
    ClassicPortraitSpec p;
    p.portrait_id = optional_str(*v, "portrait_id");
    p.expression = optional_str(*v, "expression");
    p.mirror_horizontal = optional_bool(*v, "mirror_horizontal", false);
    return p;
}

ClassicPortraitSlot parse_portrait_slot(std::string_view s) {
    if (s.empty() || s == "none") return ClassicPortraitSlot::none;
    if (s == "left") return ClassicPortraitSlot::left;
    if (s == "right") return ClassicPortraitSlot::right;
    if (s == "center") return ClassicPortraitSlot::center;
    throw std::invalid_argument("Invalid portrait active_slot: " + std::string(s));
}

std::string_view portrait_slot_name(ClassicPortraitSlot slot) noexcept {
    switch (slot) {
    case ClassicPortraitSlot::none: return "none";
    case ClassicPortraitSlot::left: return "left";
    case ClassicPortraitSlot::right: return "right";
    case ClassicPortraitSlot::center: return "center";
    }
    return "none";
}

ClassicStoryProvenance parse_provenance(std::string_view s) {
    if (s.empty() || s == "provisional_demo") return ClassicStoryProvenance::provisional_demo;
    if (s == "original_backed") return ClassicStoryProvenance::original_backed;
    if (s == "custom_script") return ClassicStoryProvenance::custom_script;
    throw std::invalid_argument("Invalid story provenance: " + std::string(s));
}

std::string_view provenance_name(ClassicStoryProvenance p) noexcept {
    switch (p) {
    case ClassicStoryProvenance::original_backed: return "original_backed";
    case ClassicStoryProvenance::provisional_demo: return "provisional_demo";
    case ClassicStoryProvenance::custom_script: return "custom_script";
    }
    return "provisional_demo";
}

void append_trilingual_json(const ClassicTrilingualText& t, std::string& out) {
    out += "{\"en\":";
    append_json_string(t.en, out);
    out += ",\"ar\":";
    append_json_string(t.ar, out);
    out += ",\"ja\":";
    append_json_string(t.ja, out);
    out += "}";
}

void append_portrait_json(const ClassicPortraitSpec& p, std::string& out) {
    out += "{\"portrait_id\":";
    append_json_string(p.portrait_id, out);
    out += ",\"expression\":";
    append_json_string(p.expression, out);
    out += ",\"mirror_horizontal\":";
    out += (p.mirror_horizontal ? "true" : "false");
    out += "}";
}

// ---------------------------------------------------------------------------
// Binary Save / Restore Helpers
// ---------------------------------------------------------------------------

constexpr std::array<std::uint8_t, 8> kCutsceneMagic = {'C', 'M', 'J', 'S', 'T', 'O', 'R', 'Y'};
constexpr std::uint16_t kCutsceneBinaryVersion = 1u;

std::uint32_t crc32_ieee(const std::uint8_t* data, std::size_t size) noexcept {
    std::uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            const std::uint32_t mask = static_cast<std::uint32_t>(-static_cast<std::int32_t>(crc & 1u));
            crc = (crc >> 1u) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

void write_u16(std::vector<std::uint8_t>& out, std::uint16_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
}

void write_u32(std::vector<std::uint8_t>& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 8u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 16u) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((v >> 24u) & 0xFFu));
}

std::uint16_t read_u16(const std::vector<std::uint8_t>& in, std::size_t& pos) {
    if (pos + 2 > in.size()) throw std::invalid_argument("Truncated cutscene state (u16)");
    const std::uint16_t v = static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(in[pos]) |
        (static_cast<std::uint16_t>(in[pos + 1]) << 8u));
    pos += 2;
    return v;
}

std::uint32_t read_u32(const std::vector<std::uint8_t>& in, std::size_t& pos) {
    if (pos + 4 > in.size()) throw std::invalid_argument("Truncated cutscene state (u32)");
    const std::uint32_t v =
        static_cast<std::uint32_t>(in[pos]) |
        (static_cast<std::uint32_t>(in[pos + 1]) << 8u) |
        (static_cast<std::uint32_t>(in[pos + 2]) << 16u) |
        (static_cast<std::uint32_t>(in[pos + 3]) << 24u);
    pos += 4;
    return v;
}

void validate_utf8_field(std::string_view s, const char* label) {
    if (!is_valid_utf8(s)) {
        throw std::invalid_argument(std::string("Invalid UTF-8 in ") + label);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Public API Implementations
// ---------------------------------------------------------------------------

std::vector<char32_t> decode_utf8_scalars(std::string_view utf8) {
    std::vector<char32_t> out;
    out.reserve(utf8.size());
    if (!decode_utf8_impl(utf8, &out)) {
        throw std::invalid_argument("Malformed UTF-8 byte sequence");
    }
    return out;
}

bool is_valid_utf8(std::string_view utf8) noexcept {
    return decode_utf8_impl(utf8, nullptr);
}

std::string encode_utf8_scalars(const std::vector<char32_t>& scalars) {
    std::string out;
    out.reserve(scalars.size());
    for (const char32_t cp : scalars) {
        append_utf8(cp, out);
    }
    return out;
}

std::string shape_arabic_utf8(std::string_view logical_utf8) {
    const auto scalars = decode_utf8_scalars(logical_utf8);
    return encode_utf8_scalars(shape_arabic_scalars(scalars));
}

std::string reorder_bidi_visual_line_utf8(std::string_view logical_utf8, bool base_rtl) {
    const auto scalars = decode_utf8_scalars(logical_utf8);
    const auto shaped = base_rtl ? shape_arabic_scalars(scalars) : scalars;
    return encode_utf8_scalars(reorder_bidi_clusters(shaped, base_rtl));
}

std::vector<ClassicDialoguePage> paginate_dialogue_text(
    std::string_view utf8_text,
    ClassicLanguage language,
    const ClassicDialogueLayoutConfig& layout) {
    if (layout.max_columns == 0 || layout.max_lines_per_page == 0) {
        throw std::invalid_argument("Dialogue layout max_columns and max_lines_per_page must be positive");
    }
    const auto scalars = decode_utf8_scalars(utf8_text);
    const bool rtl = is_classic_rtl(language);

    std::vector<ClassicDialoguePage> pages;
    ClassicDialoguePage current_page{};

    auto flush_page = [&]() {
        if (!current_page.lines.empty()) {
            pages.push_back(std::move(current_page));
            current_page = ClassicDialoguePage{};
        }
    };

    auto push_line = [&](ClassicDialogueWrappedLine line) {
        current_page.total_glyphs += line.glyph_count;
        current_page.lines.push_back(std::move(line));
        if (current_page.lines.size() >= layout.max_lines_per_page) {
            flush_page();
        }
    };

    std::size_t i = 0;
    while (i <= scalars.size()) {
        std::size_t para_end = i;
        while (para_end < scalars.size() && scalars[para_end] != U'\n' && scalars[para_end] != U'\f') {
            if (scalars[para_end] == U'\r') {
                break;
            }
            ++para_end;
        }
        std::vector<char32_t> para(
            scalars.begin() + static_cast<std::ptrdiff_t>(i),
            scalars.begin() + static_cast<std::ptrdiff_t>(para_end));
        auto wrapped = wrap_paragraph_scalars(para, rtl, layout);
        for (auto& w : wrapped) {
            push_line(std::move(w));
        }
        if (para_end >= scalars.size()) {
            break;
        }
        if (scalars[para_end] == U'\f') {
            flush_page();
            i = para_end + 1;
            if (i == scalars.size()) {
                break;
            }
            continue;
        }
        if (scalars[para_end] == U'\r') {
            i = para_end + 1;
            if (i < scalars.size() && scalars[i] == U'\n') {
                ++i;
            }
        } else {
            i = para_end + 1;
        }
    }

    flush_page();
    if (pages.empty()) {
        ClassicDialoguePage empty_page{};
        empty_page.lines.push_back(build_wrapped_line({}, rtl, layout.double_width_cjk));
        pages.push_back(std::move(empty_page));
    }
    return pages;
}

std::vector<std::string> revealed_page_visual_lines(
    const ClassicDialoguePage& page,
    std::size_t revealed_glyphs) {
    if (revealed_glyphs == 0u) {
        return {};
    }
    std::vector<std::string> out;
    std::size_t consumed = 0;
    for (const auto& line : page.lines) {
        if (consumed >= revealed_glyphs) {
            break;
        }
        const std::size_t remaining = revealed_glyphs - consumed;
        if (remaining >= line.glyph_count) {
            out.push_back(line.visual_text);
            consumed += line.glyph_count;
            continue;
        }

        // Take only the first `remaining` logical shaped clusters (preserving word-level shapes),
        // then apply BiDi visual reordering on that visible slice.
        const auto shaped_scalars = decode_utf8_scalars(line.shaped_logical_text);
        const auto shaped_clusters = split_logical_clusters(shaped_scalars, false);
        std::vector<char32_t> visible_logical;
        std::size_t taken = 0;
        for (const auto& c : shaped_clusters) {
            if (c.is_invisible) {
                visible_logical.insert(visible_logical.end(), c.scalars.begin(), c.scalars.end());
                continue;
            }
            if (taken >= remaining) {
                break;
            }
            visible_logical.insert(visible_logical.end(), c.scalars.begin(), c.scalars.end());
            ++taken;
        }
        const auto visual_slice = reorder_bidi_clusters(visible_logical, line.right_to_left);
        out.push_back(encode_utf8_scalars(visual_slice));
        break;
    }
    return out;
}

std::string revealed_page_logical_text(
    const ClassicDialoguePage& page,
    std::size_t revealed_glyphs) {
    if (revealed_glyphs == 0u) {
        return {};
    }
    std::string out;
    std::size_t consumed = 0;
    bool first = true;
    for (const auto& line : page.lines) {
        if (consumed >= revealed_glyphs) {
            break;
        }
        if (!first) {
            out.push_back('\n');
        }
        first = false;
        const std::size_t remaining = revealed_glyphs - consumed;
        if (remaining >= line.glyph_count) {
            out += line.logical_text;
            consumed += line.glyph_count;
            continue;
        }
        const auto shaped_scalars = decode_utf8_scalars(line.shaped_logical_text);
        const auto orig_scalars = decode_utf8_scalars(line.logical_text);
        // Count ratio cleanly using logical clusters (falling back safely when Lam-Alef merges 2 -> 1).
        const auto orig_clusters = split_logical_clusters(orig_scalars, false);
        std::vector<char32_t> prefix;
        std::size_t glyph_idx = 0;
        for (std::size_t ci = 0; ci < orig_clusters.size() && glyph_idx < remaining; ++ci) {
            const auto& c = orig_clusters[ci];
            prefix.insert(prefix.end(), c.scalars.begin(), c.scalars.end());
            if (!c.is_invisible) {
                if (line.right_to_left && c.scalars.size() == 1 && c.scalars[0] == 0x0644u &&
                    ci + 1 < orig_clusters.size() && !orig_clusters[ci + 1].scalars.empty()) {
                    char32_t iso = 0, fin = 0;
                    if (lam_alef_ligature(orig_clusters[ci + 1].scalars[0], iso, fin)) {
                        const auto& next_c = orig_clusters[ci + 1];
                        prefix.insert(prefix.end(), next_c.scalars.begin(), next_c.scalars.end());
                        ++ci;
                    }
                }
                ++glyph_idx;
            }
        }
        (void)shaped_scalars;
        out += encode_utf8_scalars(prefix);
        break;
    }
    return out;
}

std::string_view text_for_language(
    const ClassicTrilingualText& text,
    ClassicLanguage language,
    bool fallback_to_english) noexcept {
    const std::string* chosen = &text.en;
    if (language == ClassicLanguage::arabic) chosen = &text.ar;
    else if (language == ClassicLanguage::japanese) chosen = &text.ja;

    if (!chosen->empty() || !fallback_to_english) {
        return *chosen;
    }
    return text.en;
}

void validate_classic_story_script(const ClassicStoryScript& script) {
    if (script.format_version == 0) {
        throw std::invalid_argument("Story script format_version must be >= 1");
    }
    validate_utf8_field(script.script_id, "script_id");
    validate_utf8_field(script.entry_scene_id, "entry_scene_id");
    if (script.entry_scene_id.empty()) {
        throw std::invalid_argument("Story script entry_scene_id cannot be empty");
    }
    if (script.scenes.empty()) {
        throw std::invalid_argument("Story script must contain at least one scene");
    }

    std::unordered_set<std::string_view> scene_ids;
    for (const auto& scene : script.scenes) {
        validate_utf8_field(scene.scene_id, "scene_id");
        if (scene.scene_id.empty()) {
            throw std::invalid_argument("Scene scene_id cannot be empty");
        }
        if (!scene_ids.insert(scene.scene_id).second) {
            throw std::invalid_argument("Duplicate scene_id: " + scene.scene_id);
        }
        validate_utf8_field(scene.background_key, "scene.background_key");
        validate_utf8_field(scene.default_bgm_cue, "scene.default_bgm_cue");
        validate_utf8_field(scene.next_scene_id, "scene.next_scene_id");
        if (scene.lines.empty()) {
            throw std::invalid_argument("Scene '" + scene.scene_id + "' must contain at least one dialogue line");
        }
        for (const auto& line : scene.lines) {
            validate_utf8_field(line.background_key, "line.background_key");
            validate_utf8_field(line.left_portrait.portrait_id, "left_portrait.portrait_id");
            validate_utf8_field(line.left_portrait.expression, "left_portrait.expression");
            validate_utf8_field(line.right_portrait.portrait_id, "right_portrait.portrait_id");
            validate_utf8_field(line.right_portrait.expression, "right_portrait.expression");
            validate_utf8_field(line.bgm_cue, "line.bgm_cue");
            validate_utf8_field(line.sfx_cue, "line.sfx_cue");
            validate_utf8_field(line.speaker.en, "speaker.en");
            validate_utf8_field(line.speaker.ar, "speaker.ar");
            validate_utf8_field(line.speaker.ja, "speaker.ja");
            validate_utf8_field(line.body.en, "body.en");
            validate_utf8_field(line.body.ar, "body.ar");
            validate_utf8_field(line.body.ja, "body.ja");
            for (const auto& ch : line.choices) {
                validate_utf8_field(ch.choice_id, "choice.choice_id");
                validate_utf8_field(ch.label.en, "choice.label.en");
                validate_utf8_field(ch.label.ar, "choice.label.ar");
                validate_utf8_field(ch.label.ja, "choice.label.ja");
                validate_utf8_field(ch.next_scene_id, "choice.next_scene_id");
            }
        }
    }

    if (scene_ids.find(script.entry_scene_id) == scene_ids.end()) {
        throw std::invalid_argument("Story script entry_scene_id does not exist: " + script.entry_scene_id);
    }
    for (const auto& scene : script.scenes) {
        if (!scene.next_scene_id.empty() && scene_ids.find(scene.next_scene_id) == scene_ids.end()) {
            throw std::invalid_argument("Unknown next_scene_id target: " + scene.next_scene_id);
        }
        for (const auto& line : scene.lines) {
            for (const auto& ch : line.choices) {
                if (!ch.next_scene_id.empty() && scene_ids.find(ch.next_scene_id) == scene_ids.end()) {
                    throw std::invalid_argument("Unknown choice next_scene_id target: " + ch.next_scene_id);
                }
            }
        }
    }
}

const ClassicStoryScene* find_story_scene(const ClassicStoryScript& script, std::string_view scene_id) noexcept {
    for (const auto& scene : script.scenes) {
        if (scene.scene_id == scene_id) {
            return &scene;
        }
    }
    return nullptr;
}

ClassicStoryScript parse_classic_story_script_json(std::string_view json_utf8) {
    JsonParser parser(json_utf8);
    const JsonValue root = parser.parse_root();
    if (root.kind != JsonValue::Kind::object_val) {
        throw std::invalid_argument("Story script JSON root must be an object");
    }

    ClassicStoryScript script;
    const auto ver = optional_int(root, "format_version", 1);
    if (ver <= 0 || ver > 0xFFFFFFFFLL) {
        throw std::invalid_argument("Invalid story script format_version");
    }
    script.format_version = static_cast<std::uint32_t>(ver);
    script.script_id = optional_str(root, "script_id");
    script.entry_scene_id = require_str(root, "entry_scene_id", "story script");

    const auto* scenes_val = root.find("scenes");
    if (!scenes_val || scenes_val->kind != JsonValue::Kind::array_val) {
        throw std::invalid_argument("Missing or invalid 'scenes' array in story script");
    }

    for (const auto& sv : scenes_val->array_data) {
        if (sv.kind != JsonValue::Kind::object_val) {
            throw std::invalid_argument("Each entry in 'scenes' must be an object");
        }
        ClassicStoryScene scene;
        scene.scene_id = require_str(sv, "scene_id", "scene");
        scene.background_key = optional_str(sv, "background_key");
        scene.default_bgm_cue = optional_str(sv, "default_bgm_cue");
        scene.provenance = parse_provenance(optional_str(sv, "provenance"));
        scene.skippable = optional_bool(sv, "skippable", true);
        scene.next_scene_id = optional_str(sv, "next_scene_id");

        const auto* lines_val = sv.find("lines");
        if (!lines_val || lines_val->kind != JsonValue::Kind::array_val) {
            throw std::invalid_argument("Missing or invalid 'lines' array in scene " + scene.scene_id);
        }
        for (const auto& lv : lines_val->array_data) {
            if (lv.kind != JsonValue::Kind::object_val) {
                throw std::invalid_argument("Each entry in 'lines' must be an object");
            }
            ClassicDialogueLine line;
            line.background_key = optional_str(lv, "background_key");
            line.left_portrait = parse_portrait(lv, "left_portrait");
            line.right_portrait = parse_portrait(lv, "right_portrait");
            line.active_slot = parse_portrait_slot(optional_str(lv, "active_slot"));
            line.bgm_cue = optional_str(lv, "bgm_cue");
            line.sfx_cue = optional_str(lv, "sfx_cue");
            line.screen_flash = optional_bool(lv, "screen_flash", false);
            const auto shake = optional_int(lv, "shake_frames", 0);
            if (shake < 0 || shake > 65535) {
                throw std::invalid_argument("shake_frames must be in 0..65535");
            }
            line.shake_frames = static_cast<std::uint16_t>(shake);
            line.speaker = parse_trilingual(lv, "speaker", false);
            line.body = parse_trilingual(lv, "body", true);

            if (const auto* choices_val = lv.find("choices")) {
                if (choices_val->kind != JsonValue::Kind::array_val) {
                    throw std::invalid_argument("Expected 'choices' array in dialogue line");
                }
                for (const auto& cv : choices_val->array_data) {
                    if (cv.kind != JsonValue::Kind::object_val) {
                        throw std::invalid_argument("Each choice must be a JSON object");
                    }
                    ClassicDialogueChoice ch;
                    ch.choice_id = optional_str(cv, "choice_id");
                    ch.label = parse_trilingual(cv, "label", true);
                    ch.next_scene_id = optional_str(cv, "next_scene_id");
                    line.choices.push_back(std::move(ch));
                }
            }
            scene.lines.push_back(std::move(line));
        }
        script.scenes.push_back(std::move(scene));
    }

    validate_classic_story_script(script);
    return script;
}

std::string serialize_classic_story_script_json(const ClassicStoryScript& script) {
    validate_classic_story_script(script);
    std::string out;
    out += "{\"format_version\":";
    out += std::to_string(script.format_version);
    out += ",\"script_id\":";
    append_json_string(script.script_id, out);
    out += ",\"entry_scene_id\":";
    append_json_string(script.entry_scene_id, out);
    out += ",\"scenes\":[";
    for (std::size_t si = 0; si < script.scenes.size(); ++si) {
        if (si > 0) out.push_back(',');
        const auto& scene = script.scenes[si];
        out += "{\"scene_id\":";
        append_json_string(scene.scene_id, out);
        out += ",\"background_key\":";
        append_json_string(scene.background_key, out);
        out += ",\"default_bgm_cue\":";
        append_json_string(scene.default_bgm_cue, out);
        out += ",\"provenance\":";
        append_json_string(provenance_name(scene.provenance), out);
        out += ",\"skippable\":";
        out += (scene.skippable ? "true" : "false");
        out += ",\"next_scene_id\":";
        append_json_string(scene.next_scene_id, out);
        out += ",\"lines\":[";
        for (std::size_t li = 0; li < scene.lines.size(); ++li) {
            if (li > 0) out.push_back(',');
            const auto& line = scene.lines[li];
            out += "{\"background_key\":";
            append_json_string(line.background_key, out);
            out += ",\"left_portrait\":";
            append_portrait_json(line.left_portrait, out);
            out += ",\"right_portrait\":";
            append_portrait_json(line.right_portrait, out);
            out += ",\"active_slot\":";
            append_json_string(portrait_slot_name(line.active_slot), out);
            out += ",\"bgm_cue\":";
            append_json_string(line.bgm_cue, out);
            out += ",\"sfx_cue\":";
            append_json_string(line.sfx_cue, out);
            out += ",\"screen_flash\":";
            out += (line.screen_flash ? "true" : "false");
            out += ",\"shake_frames\":";
            out += std::to_string(line.shake_frames);
            out += ",\"speaker\":";
            append_trilingual_json(line.speaker, out);
            out += ",\"body\":";
            append_trilingual_json(line.body, out);
            out += ",\"choices\":[";
            for (std::size_t ci = 0; ci < line.choices.size(); ++ci) {
                if (ci > 0) out.push_back(',');
                const auto& ch = line.choices[ci];
                out += "{\"choice_id\":";
                append_json_string(ch.choice_id, out);
                out += ",\"label\":";
                append_trilingual_json(ch.label, out);
                out += ",\"next_scene_id\":";
                append_json_string(ch.next_scene_id, out);
                out += "}";
            }
            out += "]}";
        }
        out += "]}";
    }
    out += "]}";
    return out;
}

// ---------------------------------------------------------------------------
// Cutscene Runner
// ---------------------------------------------------------------------------

ClassicCutsceneRunner::ClassicCutsceneRunner(
    ClassicStoryScript script,
    ClassicLanguage language,
    ClassicDialogueLayoutConfig layout,
    ClassicTypewriterConfig typewriter)
    : script_(std::move(script)),
      language_(language),
      layout_(layout),
      typewriter_(typewriter) {
    validate_classic_story_script(script_);
    if (layout_.max_columns == 0 || layout_.max_lines_per_page == 0) {
        throw std::invalid_argument("Invalid dialogue layout configuration");
    }
    reset(std::nullopt);
}

void ClassicCutsceneRunner::reset(std::optional<std::string_view> scene_id) {
    const std::string_view target = scene_id.value_or(script_.entry_scene_id);
    if (!find_story_scene(script_, target)) {
        throw std::invalid_argument("Cannot reset cutscene to unknown scene_id");
    }
    state_ = ClassicCutsceneState{};
    enter_scene(target);
}

void ClassicCutsceneRunner::set_language(ClassicLanguage language) {
    language_ = language;
    if (state_.finished) {
        return;
    }
    const auto pages = current_line_pages();
    if (state_.page_index >= pages.size()) {
        state_.page_index = pages.empty() ? 0u : (pages.size() - 1u);
    }
    const std::size_t max_glyphs = pages.empty() ? 0u : pages[state_.page_index].total_glyphs;
    if (typewriter_.chars_per_tick == 0u || state_.revealed_glyphs > max_glyphs) {
        state_.revealed_glyphs = max_glyphs;
    }
}

void ClassicCutsceneRunner::set_fast_forward(bool enabled) noexcept {
    state_.fast_forward = enabled;
}

const ClassicStoryScene* ClassicCutsceneRunner::active_scene() const noexcept {
    if (state_.finished) return nullptr;
    return find_story_scene(script_, state_.current_scene_id);
}

const ClassicDialogueLine* ClassicCutsceneRunner::active_line() const noexcept {
    const auto* scene = active_scene();
    if (!scene || state_.line_index >= scene->lines.size()) {
        return nullptr;
    }
    return &scene->lines[state_.line_index];
}

std::vector<ClassicDialoguePage> ClassicCutsceneRunner::current_line_pages() const {
    const auto* line = active_line();
    if (!line) {
        return {};
    }
    const auto body = text_for_language(line->body, language_);
    return paginate_dialogue_text(body, language_, layout_);
}

void ClassicCutsceneRunner::enter_scene(std::string_view scene_id) {
    const auto* scene = find_story_scene(script_, scene_id);
    if (!scene) {
        state_.finished = true;
        return;
    }
    state_.current_scene_id = scene->scene_id;
    state_.provenance = scene->provenance;
    state_.finished = false;
    enter_line(0);
}

void ClassicCutsceneRunner::enter_line(std::size_t line_idx) {
    state_.line_index = line_idx;
    state_.page_index = 0;
    state_.selected_choice_index = 0;
    const auto pages = current_line_pages();
    const std::size_t total = pages.empty() ? 0u : pages[0].total_glyphs;
    state_.revealed_glyphs = (typewriter_.chars_per_tick == 0u) ? total : 0u;
}

void ClassicCutsceneRunner::tick(bool fast_forward_held) {
    if (state_.finished) {
        return;
    }
    ++state_.elapsed_ticks;
    const auto pages = current_line_pages();
    if (pages.empty() || state_.page_index >= pages.size()) {
        return;
    }
    const std::size_t total = pages[state_.page_index].total_glyphs;
    if (state_.revealed_glyphs >= total) {
        return;
    }
    if (typewriter_.chars_per_tick == 0u) {
        state_.revealed_glyphs = total;
        return;
    }
    std::size_t step = typewriter_.chars_per_tick;
    if (state_.fast_forward || fast_forward_held) {
        const std::size_t mult = std::max<std::uint16_t>(1u, typewriter_.fast_forward_multiplier);
        step *= mult;
    }
    state_.revealed_glyphs = std::min(total, state_.revealed_glyphs + step);
}

void ClassicCutsceneRunner::confirm() {
    if (state_.finished) {
        return;
    }
    const auto* scene = active_scene();
    const auto* line = active_line();
    if (!scene || !line) {
        state_.finished = true;
        return;
    }
    const auto pages = current_line_pages();
    const std::size_t cur_total = (state_.page_index < pages.size()) ? pages[state_.page_index].total_glyphs : 0u;

    if (state_.revealed_glyphs < cur_total) {
        state_.revealed_glyphs = cur_total;
        return;
    }
    if (state_.page_index + 1u < pages.size()) {
        ++state_.page_index;
        const std::size_t next_total = pages[state_.page_index].total_glyphs;
        state_.revealed_glyphs = (typewriter_.chars_per_tick == 0u) ? next_total : 0u;
        return;
    }
    if (!line->choices.empty()) {
        const std::size_t idx = std::min(state_.selected_choice_index, line->choices.size() - 1u);
        const std::string& target = line->choices[idx].next_scene_id;
        if (!target.empty()) {
            enter_scene(target);
        } else if (state_.line_index + 1u < scene->lines.size()) {
            enter_line(state_.line_index + 1u);
        } else if (!scene->next_scene_id.empty()) {
            enter_scene(scene->next_scene_id);
        } else {
            state_.finished = true;
        }
        return;
    }
    if (state_.line_index + 1u < scene->lines.size()) {
        enter_line(state_.line_index + 1u);
        return;
    }
    if (!scene->next_scene_id.empty()) {
        enter_scene(scene->next_scene_id);
    } else {
        state_.finished = true;
    }
}

void ClassicCutsceneRunner::select_choice(std::size_t index) {
    const auto* line = active_line();
    if (!line || line->choices.empty()) {
        throw std::invalid_argument("Current dialogue line has no choices");
    }
    if (index >= line->choices.size()) {
        throw std::invalid_argument("Dialogue choice index out of range");
    }
    state_.selected_choice_index = index;
}

void ClassicCutsceneRunner::move_choice(int delta) {
    const auto* line = active_line();
    if (!line || line->choices.empty()) {
        throw std::invalid_argument("Current dialogue line has no choices");
    }
    const std::ptrdiff_t count = static_cast<std::ptrdiff_t>(line->choices.size());
    std::ptrdiff_t idx = static_cast<std::ptrdiff_t>(state_.selected_choice_index % line->choices.size());
    idx = ((idx + delta) % count + count) % count;
    state_.selected_choice_index = static_cast<std::size_t>(idx);
}

bool ClassicCutsceneRunner::skip_scene() {
    if (state_.finished) {
        return false;
    }
    const auto* scene = active_scene();
    if (!scene) {
        return false;
    }
    if (typewriter_.skip_policy == ClassicSkipPolicy::never) {
        return false;
    }
    if (typewriter_.skip_policy == ClassicSkipPolicy::allow_if_scene_skippable && !scene->skippable) {
        return false;
    }
    state_.skipped = true;
    if (!scene->next_scene_id.empty()) {
        enter_scene(scene->next_scene_id);
    } else {
        state_.finished = true;
    }
    return true;
}

bool ClassicCutsceneRunner::skip_all() {
    if (state_.finished) {
        return false;
    }
    const auto* scene = active_scene();
    if (!scene) {
        return false;
    }
    if (typewriter_.skip_policy == ClassicSkipPolicy::never) {
        return false;
    }
    if (typewriter_.skip_policy == ClassicSkipPolicy::allow_if_scene_skippable && !scene->skippable) {
        return false;
    }
    state_.skipped = true;
    state_.finished = true;
    return true;
}

ClassicCutsceneView ClassicCutsceneRunner::current_view() const {
    ClassicCutsceneView view{};
    view.right_to_left = is_classic_rtl(language_);
    view.finished = state_.finished;
    view.skipped = state_.skipped;
    view.provenance = state_.provenance;

    const auto* scene = active_scene();
    const auto* line = active_line();
    if (!scene || !line) {
        return view;
    }

    view.scene_id = scene->scene_id;
    view.background_key = line->background_key.empty() ? scene->background_key : line->background_key;
    view.left_portrait = line->left_portrait;
    view.right_portrait = line->right_portrait;
    view.active_slot = line->active_slot;
    view.bgm_cue = line->bgm_cue.empty() ? scene->default_bgm_cue : line->bgm_cue;
    view.sfx_cue = line->sfx_cue;
    view.screen_flash = line->screen_flash;
    view.shake_frames = line->shake_frames;

    const auto speaker = text_for_language(line->speaker, language_);
    view.speaker_logical = std::string(speaker);
    view.speaker_visual = reorder_bidi_visual_line_utf8(speaker, view.right_to_left);

    const auto pages = current_line_pages();
    view.page_count = pages.size();
    view.page_index = std::min(state_.page_index, pages.empty() ? 0u : (pages.size() - 1u));
    if (!pages.empty()) {
        const auto& page = pages[view.page_index];
        const std::size_t revealed = std::min(state_.revealed_glyphs, page.total_glyphs);
        view.body_visual_lines = revealed_page_visual_lines(page, revealed);
        view.body_logical_revealed = revealed_page_logical_text(page, revealed);
        view.page_fully_revealed = (revealed >= page.total_glyphs);
    }

    const bool on_last_page = (view.page_count == 0u || view.page_index + 1u >= view.page_count);
    if (!line->choices.empty() && on_last_page && view.page_fully_revealed) {
        view.waiting_for_choice = true;
        view.selected_choice_index = std::min(state_.selected_choice_index, line->choices.size() - 1u);
        for (const auto& ch : line->choices) {
            const auto label = text_for_language(ch.label, language_);
            view.choice_logical_labels.emplace_back(label);
            view.choice_visual_labels.push_back(reorder_bidi_visual_line_utf8(label, view.right_to_left));
        }
    }
    return view;
}

std::vector<std::uint8_t> ClassicCutsceneRunner::save_binary_state() const {
    return serialize_classic_cutscene_state(state_);
}

void ClassicCutsceneRunner::restore_binary_state(const std::vector<std::uint8_t>& bytes) {
    ClassicCutsceneState candidate = deserialize_classic_cutscene_state(bytes);
    const auto* scene = find_story_scene(script_, candidate.current_scene_id);
    if (!scene) {
        throw std::invalid_argument("Saved cutscene scene_id not found in active script");
    }
    if (candidate.line_index >= scene->lines.size()) {
        throw std::invalid_argument("Saved cutscene line_index out of bounds");
    }
    const auto body = text_for_language(scene->lines[candidate.line_index].body, language_);
    const auto pages = paginate_dialogue_text(body, language_, layout_);
    if (candidate.page_index >= pages.size()) {
        throw std::invalid_argument("Saved cutscene page_index out of bounds");
    }
    if (candidate.revealed_glyphs > pages[candidate.page_index].total_glyphs) {
        throw std::invalid_argument("Saved cutscene revealed_glyphs exceeds page length");
    }
    const auto& choices = scene->lines[candidate.line_index].choices;
    if (choices.empty() && candidate.selected_choice_index != 0u) {
        throw std::invalid_argument("Saved cutscene selected_choice_index nonzero on non-choice line");
    }
    if (!choices.empty() && candidate.selected_choice_index >= choices.size()) {
        throw std::invalid_argument("Saved cutscene selected_choice_index out of bounds");
    }
    state_ = std::move(candidate);
}

std::vector<std::uint8_t> serialize_classic_cutscene_state(const ClassicCutsceneState& state) {
    validate_utf8_field(state.current_scene_id, "state.current_scene_id");
    if (state.current_scene_id.size() > 65535u) {
        throw std::invalid_argument("Cutscene scene_id exceeds binary string limit");
    }
    auto check_u32 = [](std::size_t v, const char* name) -> std::uint32_t {
        if (v > std::numeric_limits<std::uint32_t>::max()) {
            throw std::invalid_argument(std::string("Cutscene field exceeds u32: ") + name);
        }
        return static_cast<std::uint32_t>(v);
    };

    std::vector<std::uint8_t> out;
    out.reserve(40u + state.current_scene_id.size());
    out.insert(out.end(), kCutsceneMagic.begin(), kCutsceneMagic.end());
    write_u16(out, kCutsceneBinaryVersion);
    write_u16(out, static_cast<std::uint16_t>(state.current_scene_id.size()));
    out.insert(out.end(), state.current_scene_id.begin(), state.current_scene_id.end());
    write_u32(out, check_u32(state.line_index, "line_index"));
    write_u32(out, check_u32(state.page_index, "page_index"));
    write_u32(out, check_u32(state.revealed_glyphs, "revealed_glyphs"));
    write_u32(out, check_u32(state.selected_choice_index, "selected_choice_index"));
    write_u32(out, state.elapsed_ticks);
    const std::uint8_t flags = static_cast<std::uint8_t>(
        (state.fast_forward ? 1u : 0u) |
        (state.finished ? 2u : 0u) |
        (state.skipped ? 4u : 0u));
    out.push_back(flags);
    out.push_back(static_cast<std::uint8_t>(state.provenance));

    const std::uint32_t crc = crc32_ieee(out.data(), out.size());
    write_u32(out, crc);
    return out;
}

ClassicCutsceneState deserialize_classic_cutscene_state(const std::vector<std::uint8_t>& bytes) {
    if (bytes.size() < 8u + 2u + 2u + 20u + 2u + 4u) {
        throw std::invalid_argument("Truncated cutscene binary state");
    }
    if (!std::equal(kCutsceneMagic.begin(), kCutsceneMagic.end(), bytes.begin())) {
        throw std::invalid_argument("Invalid cutscene binary magic header");
    }
    std::size_t pos = 8;
    const std::uint16_t version = read_u16(bytes, pos);
    if (version != kCutsceneBinaryVersion) {
        throw std::invalid_argument("Unsupported cutscene binary version");
    }
    const std::uint16_t id_len = read_u16(bytes, pos);
    const std::size_t expected_size = 8u + 2u + 2u + id_len + 20u + 2u + 4u;
    if (bytes.size() != expected_size) {
        throw std::invalid_argument("Invalid cutscene binary state length");
    }
    const std::uint32_t payload_crc = crc32_ieee(bytes.data(), bytes.size() - 4u);
    std::size_t crc_pos = bytes.size() - 4u;
    const std::uint32_t stored_crc = read_u32(bytes, crc_pos);
    if (payload_crc != stored_crc) {
        throw std::invalid_argument("Cutscene binary state CRC mismatch");
    }

    ClassicCutsceneState out{};
    out.current_scene_id.assign(
        reinterpret_cast<const char*>(bytes.data() + pos),
        static_cast<std::size_t>(id_len));
    validate_utf8_field(out.current_scene_id, "saved current_scene_id");
    pos += id_len;
    out.line_index = read_u32(bytes, pos);
    out.page_index = read_u32(bytes, pos);
    out.revealed_glyphs = read_u32(bytes, pos);
    out.selected_choice_index = read_u32(bytes, pos);
    out.elapsed_ticks = read_u32(bytes, pos);
    const std::uint8_t flags = bytes[pos++];
    if ((flags & ~0x07u) != 0u) {
        throw std::invalid_argument("Unknown flags in cutscene binary state");
    }
    out.fast_forward = (flags & 1u) != 0u;
    out.finished = (flags & 2u) != 0u;
    out.skipped = (flags & 4u) != 0u;
    const std::uint8_t prov_raw = bytes[pos++];
    if (prov_raw > static_cast<std::uint8_t>(ClassicStoryProvenance::custom_script)) {
        throw std::invalid_argument("Invalid provenance in cutscene binary state");
    }
    out.provenance = static_cast<ClassicStoryProvenance>(prov_raw);
    return out;
}

// ---------------------------------------------------------------------------
// Canonical Story Expressions, 34-Stage Interludes & Story Self-Check
// ---------------------------------------------------------------------------

namespace {

std::string to_lower_ascii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char ch : s) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

std::uint64_t fnv1a64_step(std::uint64_t h, std::string_view sv) noexcept {
    for (unsigned char ch : sv) {
        h ^= static_cast<std::uint64_t>(ch);
        h *= 1099511628211ULL;
    }
    return h;
}

std::uint64_t fnv1a64_u64(std::uint64_t h, std::uint64_t v) noexcept {
    for (int i = 0; i < 8; ++i) {
        h ^= (v & 0xFFu);
        h *= 1099511628211ULL;
        v >>= 8u;
    }
    return h;
}

struct ActStoryTheme {
    std::uint8_t act_index;
    std::string_view default_scene_id;
    std::string_view speaker_id;
    std::string_view rival_id;
    std::string_view en_act;
    std::string_view ar_act;
    std::string_view ja_act;
    std::string_view en_beat;
    std::string_view ar_beat;
    std::string_view ja_beat;
};

constexpr std::array<ActStoryTheme, 5> kActThemes = {{
    {
        0u,
        "kickoff_intro",
        "tsubasa",
        "roberto",
        "Rio Youth Cup",
        "\xD9\x83\xD8\xA3\xD8\xB3 \xD8\xB1\xD9\x8A\xD9\x88 \xD9\x84\xD9\x84\xD8\xB4\xD8\xA8\xD8\xA7\xD8\xA8",
        "\xE3\x83\xAA\xE3\x82\xAA\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9\xE3\x82\xAB\xE3\x83\x83\xE3\x83\x97",
        "Sao Paulo pushes forward behind Tsubasa and Roberto!",
        "\xD8\xB3\xD8\xA7\xD9\x88 \xD8\xA8\xD8\xA7\xD9\x88\xD9\x84\xD9\x88 \xD9\x8A\xD8\xAA\xD9\x82\xD8\xAF\xD9\x85 \xD8\xA8\xD9\x82\xD9\x8A\xD8\xA7\xD8\xAF\xD8\xA9 \xD8\xAA\xD8\xB3\xD9\x88\xD8\xA8\xD8\xA7\xD8\xB3\xD8\xA7 \xD9\x88\xD8\xB1\xD9\x88\xD8\xA8\xD8\xB1\xD8\xAA\xD9\x88!",
        "\xE3\x82\xB5\xE3\x83\xB3\xE3\x83\x91\xE3\x82\xA6\xE3\x83\xAD\xE3\x80\x81\xE7\xBF\xBC\xE3\x81\xA8\xE3\x83\xAD\xE3\x83\x99\xE3\x83\xAB\xE3\x83\x88\xE3\x81\xAE\xE6\x8C\x91\xE6\x88\xA6\xE3\x81\x8C\xE5\xA7\x8B\xE3\x81\xBE\xE3\x82\x8B\xEF\xBC\x81"
    },
    {
        1u,
        "halftime_talk",
        "misaki",
        "hyuga",
        "Japan Nationals",
        "\xD8\xA8\xD8\xB7\xD9\x88\xD9\x84\xD8\xA9 \xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x86 \xD8\xA7\xD9\x84\xD9\x88\xD8\xB7\xD9\x86\xD9\x8A\xD8\xA9",
        "\xE5\x85\xA8\xE6\x97\xA5\xE6\x9C\xAC\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9\xE9\x81\xB8\xE6\x89\x8B\xE6\xA8\xA9",
        "Nankatsu coordinates tight passing against Japan's fierce rivals.",
        "\xD9\x86\xD8\xA7\xD9\x86\xD9\x83\xD8\xA7\xD8\xAA\xD8\xB3\xD9\x88 \xD9\x8A\xD9\x86\xD8\xB3\xD9\x82 \xD8\xA7\xD9\x84\xD8\xAA\xD9\x85\xD8\xB1\xD9\x8A\xD8\xB1\xD8\xA7\xD8\xAA \xD8\xA3\xD9\x85\xD8\xA7\xD9\x85 \xD9\x85\xD9\x86\xD8\xA7\xD9\x81\xD8\xB3\xD9\x8A \xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x86 \xD8\xA7\xD9\x84\xD8\xA3\xD9\x82\xD9\x88\xD9\x8A\xD8\xA7\xD8\xA1.",
        "\xE5\x8D\x97\xE8\x91\x9B\xE3\x82\xA4\xE3\x83\xAC\xE3\x83\x96\xE3\x83\xB3\xE3\x80\x81\xE5\xBC\xB7\xE6\x95\xB5\xE9\x81\x94\xE3\x81\xA8\xE3\x81\xAE\xE6\xBF\x80\xE9\x97\x98\xE3\x81\xB8\xEF\xBC\x81"
    },
    {
        2u,
        "kickoff_intro",
        "tsubasa",
        "roberto",
        "Brazil Finals",
        "\xD9\x86\xD9\x87\xD8\xA7\xD8\xA6\xD9\x8A\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD8\xA8\xD8\xB1\xD8\xA7\xD8\xB2\xD9\x8A\xD9\x84",
        "\xE3\x83\x96\xE3\x83\xA9\xE3\x82\xB8\xE3\x83\xAB\xE6\xB1\xBA\xE5\x8B\x9D\xE3\x83\xAA\xE3\x83\xBC\xE3\x82\xB0",
        "Tsubasa tests his Drive Shot against Brazil's top clubs!",
        "\xD8\xAA\xD8\xB3\xD9\x88\xD8\xA8\xD8\xA7\xD8\xB3\xD8\xA7 \xD9\x8A\xD8\xAE\xD8\xAA\xD8\xA8\xD8\xB1 \xD8\xAA\xD8\xB3\xD8\xAF\xD9\x8A\xD8\xAF\xD8\xAA\xD9\x87 \xD8\xA7\xD9\x84\xD9\x84\xD9\x88\xD9\x84\xD8\xA8\xD9\x8A\xD8\xA9 \xD8\xA3\xD9\x85\xD8\xA7\xD9\x85 \xD8\xA3\xD9\x86\xD8\xAF\xD9\x8A\xD8\xA9 \xD8\xA7\xD9\x84\xD8\xA8\xD8\xB1\xD8\xA7\xD8\xB2\xD9\x8A\xD9\x84!",
        "\xE7\xBF\xBC\xE3\x81\xAE\xE3\x83\x89\xE3\x83\xA9\xE3\x82\xA4\xE3\x83\x96\xE3\x82\xB7\xE3\x83\xA5\xE3\x83\xBC\xE3\x83\x88\xE3\x81\x8C\xE3\x83\x96\xE3\x83\xA9\xE3\x82\xB8\xE3\x83\xAB\xE5\x8B\xA2\xE3\x81\xAB\xE6\x8C\x91\xE3\x82\x80\xEF\xBC\x81"
    },
    {
        3u,
        "kickoff_intro",
        "hyuga",
        "wakabayashi",
        "Asian Qualifiers",
        "\xD8\xA7\xD9\x84\xD8\xAA\xD8\xB5\xD9\x81\xD9\x8A\xD8\xA7\xD8\xAA \xD8\xA7\xD9\x84\xD8\xA2\xD8\xB3\xD9\x8A\xD9\x88\xD9\x8A\xD8\xA9",
        "\xE3\x82\xA2\xE3\x82\xB8\xE3\x82\xA2\xE4\xBA\x88\xE9\x81\xB8",
        "Japan unites across Asia with Wakabayashi and Hyuga firing together.",
        "\xD9\x85\xD9\x86\xD8\xAA\xD8\xAE\xD8\xA8 \xD8\xA7\xD9\x84\xD9\x8A\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x86 \xD9\x8A\xD8\xAA\xD8\xAD\xD8\xAF \xD8\xA8\xD9\x82\xD9\x8A\xD8\xA7\xD8\xAF\xD8\xA9 \xD9\x88\xD8\xA7\xD9\x83\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x8A\xD8\xA7\xD8\xB4\xD9\x8A \xD9\x88\xD9\x87\xD9\x8A\xD9\x88\xD8\xAC\xD8\xA7.",
        "\xE8\x8B\xA5\xE6\x9E\x97\xE3\x81\xA8\xE6\x97\xA5\xE5\x90\x91\xE3\x82\x82\xE5\x90\x88\xE6\xB5\x81\xE3\x81\x97\xE3\x80\x81\xE3\x82\xA2\xE3\x82\xB8\xE3\x82\xA2\xE4\xBA\x88\xE9\x81\xB8\xE3\x82\x92\xE7\xAA\x81\xE7\xA0\xB4\xE3\x81\x9B\xE3\x82\x88\xEF\xBC\x81"
    },
    {
        4u,
        "goal_scored_beat",
        "tsubasa",
        "wakabayashi",
        "World Youth Cup",
        "\xD9\x83\xD8\xA3\xD8\xB3 \xD8\xA7\xD9\x84\xD8\xB9\xD8\xA7\xD9\x84\xD9\x85 \xD9\x84\xD9\x84\xD8\xB4\xD8\xA8\xD8\xA7\xD8\xA8",
        "\xE3\x83\xAF\xE3\x83\xBC\xE3\x83\xAB\xE3\x83\x89\xE3\x83\xA6\xE3\x83\xBC\xE3\x82\xB9\xE5\xA4\xA7\xE4\xBC\x9A",
        "The world stage awaits every ounce of team spirit and grit!",
        "\xD9\x85\xD8\xB3\xD8\xB1\xD8\xAD \xD8\xA7\xD9\x84\xD8\xB9\xD8\xA7\xD9\x84\xD9\x85 \xD9\x8A\xD9\x86\xD8\xAA\xD8\xB8\xD8\xB1 \xD9\x83\xD9\x84 \xD8\xB9\xD8\xB2\xD9\x8A\xD9\x85\xD8\xA9 \xD9\x88\xD8\xB1\xD9\x88\xD8\xAD \xD8\xA7\xD9\x84\xD9\x81\xD8\xB1\xD9\x8A\xD9\x82!",
        "\xE4\xB8\x96\xE7\x95\x8C\xE3\x81\xAE\xE9\xA0\x82\xE7\x82\xB9\xE3\x82\x92\xE3\x81\x8B\xE3\x81\x91\xE3\x81\x9F\xE6\xB1\xBA\xE6\x88\xA6\xE3\x81\xAE\xE8\x88\x9E\xE5\x8F\xB0\xE3\x81\xB8\xEF\xBC\x81"
    }
}};

std::uint8_t act_for_stage0(std::uint8_t stage0) noexcept {
    if (stage0 <= 5u) return 0u;
    if (stage0 <= 12u) return 1u;
    if (stage0 <= 20u) return 2u;
    if (stage0 <= 25u) return 3u;
    return 4u;
}

} // namespace

bool is_canonical_story_expression(std::string_view expr) noexcept {
    for (const auto k : kCanonicalStoryExpressions) {
        if (expr == k) {
            return true;
        }
    }
    return false;
}

bool is_valid_story_expression(std::string_view expr, bool allow_legacy_aliases) noexcept {
    if (expr.empty()) {
        return false;
    }
    const std::string lower = to_lower_ascii(expr);
    if (is_canonical_story_expression(lower)) {
        return true;
    }
    if (!allow_legacy_aliases) {
        return false;
    }
    return lower == "calm" || lower == "focused" || lower == "intense" ||
           lower == "shock" || lower == "angry" || lower == "smile" ||
           lower == "joy" || lower == "tired";
}

std::string_view canonicalize_story_expression(std::string_view expr) noexcept {
    if (expr.empty()) {
        return "neutral";
    }
    const std::string lower = to_lower_ascii(expr);
    if (lower == "neutral" || lower == "calm" || lower == "focused") return "neutral";
    if (lower == "determined" || lower == "intense") return "determined";
    if (lower == "shocked" || lower == "shock") return "shocked";
    if (lower == "shouting" || lower == "angry") return "shouting";
    if (lower == "smiling" || lower == "smile" || lower == "joy") return "smiling";
    if (lower == "exhausted" || lower == "tired") return "exhausted";
    return "neutral";
}

ClassicStageStorySummary classic_stage_story_summary(std::uint8_t stage0) {
    if (stage0 >= 34u) {
        throw std::invalid_argument("Classic story stage must be in 0..33");
    }
    const std::uint8_t act_idx = act_for_stage0(stage0);
    const auto& theme = kActThemes[act_idx];
    const unsigned stage1 = static_cast<unsigned>(stage0) + 1u;

    ClassicStageStorySummary out{};
    out.stage_one_based = static_cast<std::uint8_t>(stage1);
    out.act_index = act_idx;
    out.default_scene_id = theme.default_scene_id;
    out.speaker_portrait_id = theme.speaker_id;
    out.rival_portrait_id = theme.rival_id;

    // Deterministic canonical expression pairing rotating across all 6 canonical expressions.
    static constexpr std::array<std::string_view, 6> kHeroExprs = {
        "determined", "smiling", "shouting", "neutral", "shocked", "exhausted"
    };
    static constexpr std::array<std::string_view, 6> kRivalExprs = {
        "neutral", "determined", "shocked", "shouting", "exhausted", "smiling"
    };
    out.speaker_expression = kHeroExprs[static_cast<std::size_t>(stage0) % kHeroExprs.size()];
    out.rival_expression = kRivalExprs[(static_cast<std::size_t>(stage0) + static_cast<std::size_t>(act_idx)) % kRivalExprs.size()];

    if (stage0 == 9u) {
        out.halftime_cutscene_id = std::uint8_t{10u};
        out.speaker_portrait_id = "misugi";
        out.speaker_expression = "exhausted";
    } else if (stage0 == 32u) {
        out.halftime_cutscene_id = std::uint8_t{33u};
        out.speaker_portrait_id = "tsubasa";
        out.speaker_expression = "shouting";
    }

    const std::string s_num = std::to_string(stage1);
    out.interlude_title.en = "Stage " + s_num + "/34 - " + std::string(theme.en_act);
    out.interlude_title.ar =
        "\xD8\xA7\xD9\x84\xD9\x85\xD8\xB1\xD8\xAD\xD9\x84\xD8\xA9 " + s_num + "/34 - " + std::string(theme.ar_act);
    out.interlude_title.ja =
        "\xE3\x82\xB9\xE3\x83\x86\xE3\x83\xBC\xE3\x82\xB8 " + s_num + "/34 - " + std::string(theme.ja_act);

    out.interlude_line.en = "[Match " + s_num + "] " + std::string(theme.en_beat);
    out.interlude_line.ar = "[\xD9\x85\xD8\xA8\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xA9 " + s_num + "] " + std::string(theme.ar_beat);
    out.interlude_line.ja = "[\xE7\xAC\xAC" + s_num + "\xE8\xA9\xA6\xE5\x90\x88] " + std::string(theme.ja_beat);
    return out;
}

ClassicStoryScene build_classic_stage_interlude_scene(std::uint8_t stage0) {
    const auto sum = classic_stage_story_summary(stage0);
    ClassicStoryScene scene{};
    scene.scene_id = "stage_" + std::to_string(static_cast<unsigned>(sum.stage_one_based)) + "_interlude";
    scene.background_key = (sum.halftime_cutscene_id.has_value() || sum.act_index == 1u)
        ? "locker_room" : "pitch_kickoff";
    scene.default_bgm_cue = sum.halftime_cutscene_id.has_value() ? "halftime_tactics" : "home_possession";
    scene.provenance = ClassicStoryProvenance::provisional_demo;
    scene.skippable = true;

    const auto speaker_names = [](std::string_view pid) -> ClassicTrilingualText {
        if (pid == "misaki") {
            return {"Taro Misaki", "\xD8\xAA\xD8\xA7\xD8\xB1\xD9\x88 \xD9\x85\xD9\x8A\xD8\xB3\xD8\xA7\xD9\x83\xD9\x8A", "\xE5\xB2\xAC\xE5\xA4\xAA\xE9\x83\x8E"};
        }
        if (pid == "hyuga") {
            return {"Kojiro Hyuga", "\xD9\x83\xD9\x88\xD8\xAC\xD9\x8A\xD8\xB1\xD9\x88 \xD9\x87\xD9\x8A\xD9\x88\xD8\xAC\xD8\xA7", "\xE6\x97\xA5\xE5\x90\x91\xE5\xB0\x8F\xE6\xAC\xA1\xE9\x83\x8E"};
        }
        if (pid == "misugi") {
            return {"Jun Misugi", "\xD8\xAC\xD9\x88\xD9\x86 \xD9\x85\xD9\x8A\xD8\xB3\xD9\x88\xD8\xBA\xD9\x8A", "\xE4\xB8\x89\xE6\x9D\x89\xE6\xB7\xB3"};
        }
        if (pid == "wakabayashi") {
            return {"Genzo Wakabayashi", "\xD8\xAC\xD9\x8A\xD9\x86\xD8\xB2\xD9\x88 \xD9\x88\xD8\xA7\xD9\x83\xD8\xA7\xD8\xA8\xD8\xA7\xD9\x8A\xD8\xA7\xD8\xB4\xD9\x8A", "\xE8\x8B\xA5\xE6\x9E\x97\xE6\xBA\x90\xE4\xB8\x89"};
        }
        if (pid == "roberto") {
            return {"Roberto Hongo", "\xD8\xB1\xD9\x88\xD8\xA8\xD8\xB1\xD8\xAA\xD9\x88 \xD9\x87\xD9\x88\xD9\x86\xD8\xAC\xD9\x88", "\xE3\x83\xAD\xE3\x83\x99\xE3\x83\xAB\xE3\x83\x88\xE6\x9C\xAC\xE9\x83\xB7"};
        }
        return {"Tsubasa Ozora", "\xD8\xAA\xD8\xB3\xD9\x88\xD8\xA8\xD8\xA7\xD8\xB3\xD8\xA7 \xD8\xA3\xD9\x88\xD8\xB2\xD9\x88\xD8\xB1\xD8\xA7", "\xE5\xA4\xA7\xE7\xA9\xBA\xE7\xBF\xBC"};
    };

    ClassicDialogueLine line0{};
    line0.left_portrait = {std::string(sum.speaker_portrait_id), std::string(sum.speaker_expression), false};
    line0.right_portrait = {std::string(sum.rival_portrait_id), std::string(sum.rival_expression), true};
    line0.active_slot = ClassicPortraitSlot::left;
    line0.speaker = speaker_names(sum.speaker_portrait_id);
    line0.body = sum.interlude_line;
    scene.lines.push_back(std::move(line0));

    ClassicDialogueLine line1{};
    line1.left_portrait = {std::string(sum.speaker_portrait_id), std::string(sum.speaker_expression), false};
    line1.right_portrait = {std::string(sum.rival_portrait_id), std::string(sum.rival_expression), true};
    line1.active_slot = ClassicPortraitSlot::right;
    line1.speaker = speaker_names(sum.rival_portrait_id);
    line1.body = sum.interlude_title;
    scene.lines.push_back(std::move(line1));
    return scene;
}

ClassicStorySelfCheckReport run_classic_story_self_check(const ClassicStoryScript& script) {
    ClassicStorySelfCheckReport report{};
    report.stage_count = 34u;
    report.canonical_expression_count = kCanonicalStoryExpressions.size();
    report.script_id = script.script_id;
    report.entry_scene_id = script.entry_scene_id;
    try {
        validate_classic_story_script(script);
        report.script_valid = true;
    } catch (...) {
        report.script_valid = false;
    }

    std::uint64_t h = 14695981039346656037ULL;
    h = fnv1a64_step(h, script.script_id);
    h = fnv1a64_step(h, script.entry_scene_id);

    for (std::uint8_t s0 = 0u; s0 < 34u; ++s0) {
        const auto sum = classic_stage_story_summary(s0);
        const bool expr_ok =
            is_canonical_story_expression(sum.speaker_expression) &&
            is_canonical_story_expression(sum.rival_expression);
        if (!expr_ok) {
            ++report.invalid_expression_count;
        }
        const bool en_ok = !sum.interlude_title.en.empty() && !sum.interlude_line.en.empty();
        const bool ar_ok = !sum.interlude_title.ar.empty() && !sum.interlude_line.ar.empty();
        const bool ja_ok = !sum.interlude_title.ja.empty() && !sum.interlude_line.ja.empty();
        if (!en_ok) ++report.missing_en_count;
        if (!ar_ok) ++report.missing_ar_count;
        if (!ja_ok) ++report.missing_ja_count;
        if (sum.halftime_cutscene_id.has_value()) {
            ++report.halftime_cutscene_stage_count;
        }
        if (expr_ok && en_ok && ar_ok && ja_ok && !sum.default_scene_id.empty()) {
            ++report.covered_stage_count;
        }
        h = fnv1a64_u64(h, sum.stage_one_based);
        h = fnv1a64_step(h, sum.speaker_expression);
        h = fnv1a64_step(h, sum.rival_expression);
        h = fnv1a64_step(h, sum.interlude_title.en);
    }

    std::unordered_set<std::string_view> branch_targets;
    report.scene_count = script.scenes.size();
    for (const auto& sc : script.scenes) {
        h = fnv1a64_step(h, sc.scene_id);
        if (!sc.next_scene_id.empty()) {
            branch_targets.insert(sc.next_scene_id);
        }
        for (const auto& ln : sc.lines) {
            ++report.total_line_count;
            if (!ln.left_portrait.expression.empty() &&
                !is_valid_story_expression(ln.left_portrait.expression, true)) {
                ++report.invalid_expression_count;
            }
            if (!ln.right_portrait.expression.empty() &&
                !is_valid_story_expression(ln.right_portrait.expression, true)) {
                ++report.invalid_expression_count;
            }
            if (ln.body.en.empty()) ++report.missing_en_count;
            if (ln.body.ar.empty()) ++report.missing_ar_count;
            if (ln.body.ja.empty()) ++report.missing_ja_count;
            const bool any_spk = !ln.speaker.en.empty() || !ln.speaker.ar.empty() || !ln.speaker.ja.empty();
            if (any_spk) {
                if (ln.speaker.en.empty()) ++report.missing_en_count;
                if (ln.speaker.ar.empty()) ++report.missing_ar_count;
                if (ln.speaker.ja.empty()) ++report.missing_ja_count;
            }
            for (const auto& ch : ln.choices) {
                ++report.choice_count;
                if (!ch.next_scene_id.empty()) {
                    branch_targets.insert(ch.next_scene_id);
                }
                if (ch.label.en.empty()) ++report.missing_en_count;
                if (ch.label.ar.empty()) ++report.missing_ar_count;
                if (ch.label.ja.empty()) ++report.missing_ja_count;
            }
            h = fnv1a64_step(h, ln.body.en);
            h = fnv1a64_step(h, ln.left_portrait.expression);
            h = fnv1a64_step(h, ln.right_portrait.expression);
        }
    }
    report.branch_target_count = branch_targets.size();
    h = fnv1a64_u64(h, report.scene_count);
    h = fnv1a64_u64(h, report.total_line_count);
    h = fnv1a64_u64(h, report.choice_count);
    h = fnv1a64_u64(h, report.branch_target_count);
    report.digest = h;

    report.all_checks_passed =
        report.script_valid &&
        report.covered_stage_count == report.stage_count &&
        report.invalid_expression_count == 0u &&
        report.missing_en_count == 0u &&
        report.missing_ar_count == 0u &&
        report.missing_ja_count == 0u;
    return report;
}

std::string format_classic_story_self_check_json(const ClassicStorySelfCheckReport& report) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string digest_hex;
    digest_hex.reserve(16u);
    for (int shift = 60; shift >= 0; shift -= 4) {
        digest_hex.push_back(kHex[(report.digest >> static_cast<unsigned>(shift)) & 0xFu]);
    }

    std::string out;
    out.reserve(512u);
    out += "{\"all_checks_passed\":";
    out += (report.all_checks_passed ? "true" : "false");
    out += ",\"script_valid\":";
    out += (report.script_valid ? "true" : "false");
    out += ",\"script_id\":";
    append_json_string(report.script_id, out);
    out += ",\"entry_scene_id\":";
    append_json_string(report.entry_scene_id, out);
    out += ",\"stage_count\":";
    out += std::to_string(report.stage_count);
    out += ",\"covered_stage_count\":";
    out += std::to_string(report.covered_stage_count);
    out += ",\"halftime_cutscene_stage_count\":";
    out += std::to_string(report.halftime_cutscene_stage_count);
    out += ",\"scene_count\":";
    out += std::to_string(report.scene_count);
    out += ",\"total_line_count\":";
    out += std::to_string(report.total_line_count);
    out += ",\"choice_count\":";
    out += std::to_string(report.choice_count);
    out += ",\"branch_target_count\":";
    out += std::to_string(report.branch_target_count);
    out += ",\"canonical_expressions\":[";
    for (std::size_t i = 0u; i < kCanonicalStoryExpressions.size(); ++i) {
        if (i > 0u) out.push_back(',');
        append_json_string(kCanonicalStoryExpressions[i], out);
    }
    out += "],\"invalid_expression_count\":";
    out += std::to_string(report.invalid_expression_count);
    out += ",\"missing_en_count\":";
    out += std::to_string(report.missing_en_count);
    out += ",\"missing_ar_count\":";
    out += std::to_string(report.missing_ar_count);
    out += ",\"missing_ja_count\":";
    out += std::to_string(report.missing_ja_count);
    out += ",\"story_digest\":";
    append_json_string(digest_hex, out);
    out.push_back('}');
    return out;
}

} // namespace captain
