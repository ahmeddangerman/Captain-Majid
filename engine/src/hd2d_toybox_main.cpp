#include "captain/hd2d_cube_lut.hpp"
#include "captain/hd2d_gl_postprocess.hpp"
#include "captain/hd2d_toybox_session.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

bool read_text_file(
    const std::string& path_utf8,
    std::string& out_text,
    std::string& err,
    std::size_t max_bytes = captain::kHd2dToyboxMaxJsonBytes) {
    std::error_code ec;
    const auto p = std::filesystem::u8path(path_utf8);
    if (!std::filesystem::is_regular_file(p, ec)) {
        err = "File not found: " + path_utf8;
        return false;
    }
    const auto sz = std::filesystem::file_size(p, ec);
    if (ec || sz > max_bytes) {
        err = "Invalid file size: " + path_utf8;
        return false;
    }
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        err = "Unable to open file: " + path_utf8;
        return false;
    }
    out_text.assign(static_cast<std::size_t>(sz), '\0');
    if (sz > 0u && !in.read(out_text.data(), static_cast<std::streamsize>(sz))) {
        err = "Failed reading file: " + path_utf8;
        return false;
    }
    return true;
}

bool read_raw_bytes(const std::string& path_utf8, std::vector<std::uint8_t>& out, std::string& err) {
    std::error_code ec;
    const auto p = std::filesystem::u8path(path_utf8);
    const auto sz = std::filesystem::file_size(p, ec);
    if (ec || sz == 0u || sz > 256u * 256u * 4u) {
        err = "Invalid raw sprite buffer size: " + path_utf8;
        return false;
    }
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        err = "Unable to open raw sprite file: " + path_utf8;
        return false;
    }
    out.resize(static_cast<std::size_t>(sz));
    if (!in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(sz))) {
        err = "Failed reading raw sprite file: " + path_utf8;
        return false;
    }
    return true;
}

bool parse_strict_float(const char* raw, float& out) noexcept {
    if (raw == nullptr || *raw == '\0') {
        return false;
    }
    char* end = nullptr;
    const float parsed = std::strtof(raw, &end);
    if (end == raw || end == nullptr || *end != '\0' || !std::isfinite(parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

bool parse_strict_u32(const char* raw, std::uint32_t& out) noexcept {
    if (raw == nullptr || *raw == '\0' || *raw == '-') {
        return false;
    }
    char* end = nullptr;
    const unsigned long parsed = std::strtoul(raw, &end, 10);
    if (end == raw || end == nullptr || *end != '\0' || parsed > 0xFFFFFFFFUL) {
        return false;
    }
    out = static_cast<std::uint32_t>(parsed);
    return true;
}

std::string json_escape_str(std::string_view sv) {
    std::string out;
    out.reserve(sv.size() + 8u);
    out.push_back('"');
    for (unsigned char ch : sv) {
        switch (ch) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (ch < 0x20u) {
                char hex_buf[8]{};
                std::snprintf(hex_buf, sizeof(hex_buf), "\\u%04x", static_cast<unsigned>(ch));
                out += hex_buf;
            } else {
                out.push_back(static_cast<char>(ch));
            }
            break;
        }
    }
    out.push_back('"');
    return out;
}

std::uint64_t fnv1a_lut_digest(const captain::Hd2dCubeLut3D& lut) noexcept {
    std::uint64_t h = 14695981039346656037ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    const auto* bytes = reinterpret_cast<const unsigned char*>(lut.entries.data());
    const std::size_t nbytes = lut.entries.size() * sizeof(captain::Hd2dCubeLutRgb);
    for (std::size_t i = 0u; i < nbytes; ++i) {
        h ^= static_cast<std::uint64_t>(bytes[i]);
        h *= kPrime;
    }
    return h;
}

std::string hex_u64(std::uint64_t v) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string s = "0x";
    for (int b = 15; b >= 0; --b) {
        s.push_back(kHex[(v >> (b * 4)) & 0xFu]);
    }
    return s;
}

std::int64_t file_mtime_token(const std::string& path_utf8) {
    if (path_utf8.empty()) {
        return -1;
    }
    std::error_code ec;
    const auto p = std::filesystem::u8path(path_utf8);
    if (!std::filesystem::is_regular_file(p, ec)) {
        return -1;
    }
    const auto ft = std::filesystem::last_write_time(p, ec);
    if (ec) {
        return -1;
    }
    const auto sz = std::filesystem::file_size(p, ec);
    const auto ns = ft.time_since_epoch().count();
    return static_cast<std::int64_t>(ns ^ (static_cast<std::uint64_t>(sz) * 1315423911ULL));
}

struct MiniJsonValue {
    enum class Kind { null_v, bool_v, num_v, str_v, arr_v, obj_v };
    Kind kind = Kind::null_v;
    bool bval = false;
    double nval = 0.0;
    std::string sval{};
    std::vector<MiniJsonValue> arr{};
    std::map<std::string, MiniJsonValue> obj{};

    const MiniJsonValue* find(std::string_view key) const {
        if (kind != Kind::obj_v) {
            return nullptr;
        }
        for (const auto& kv : obj) {
            if (kv.first == key) {
                return &kv.second;
            }
        }
        return nullptr;
    }

    std::string get_str(std::string_view key, std::string def = {}) const {
        const auto* v = find(key);
        return (v != nullptr && v->kind == Kind::str_v) ? v->sval : def;
    }

    bool get_bool(std::string_view key, bool def = false) const {
        const auto* v = find(key);
        return (v != nullptr && v->kind == Kind::bool_v) ? v->bval : def;
    }

    double get_num(std::string_view key, double def = 0.0) const {
        const auto* v = find(key);
        return (v != nullptr && v->kind == Kind::num_v) ? v->nval : def;
    }

    bool has_key(std::string_view key) const {
        return find(key) != nullptr;
    }
};

class MiniJsonParser {
public:
    explicit MiniJsonParser(std::string_view src) noexcept : src_(src) {}

    bool parse(MiniJsonValue& out, std::string& err) {
        skip_ws();
        if (!parse_value(out, err, 0)) {
            return false;
        }
        skip_ws();
        if (pos_ != src_.size()) {
            err = "Trailing characters after JSON value";
            return false;
        }
        return true;
    }

private:
    std::string_view src_;
    std::size_t pos_ = 0u;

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

    bool parse_string(std::string& out, std::string& err) {
        if (pos_ >= src_.size() || src_[pos_] != '"') {
            err = "Expected string quote";
            return false;
        }
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') {
                return true;
            }
            if (c == '\\') {
                if (pos_ >= src_.size()) {
                    err = "Unterminated escape in JSON string";
                    return false;
                }
                const char esc = src_[pos_++];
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
                    if (pos_ + 4u > src_.size()) {
                        err = "Incomplete \\u escape in JSON string";
                        return false;
                    }
                    std::uint32_t cp = 0u;
                    for (int k = 0; k < 4; ++k) {
                        const char hc = src_[pos_++];
                        cp <<= 4;
                        if (hc >= '0' && hc <= '9') cp |= static_cast<std::uint32_t>(hc - '0');
                        else if (hc >= 'a' && hc <= 'f') cp |= static_cast<std::uint32_t>(hc - 'a' + 10);
                        else if (hc >= 'A' && hc <= 'F') cp |= static_cast<std::uint32_t>(hc - 'A' + 10);
                        else {
                            err = "Invalid hex digit in \\u escape";
                            return false;
                        }
                    }
                    if (cp < 0x80u) {
                        out.push_back(static_cast<char>(cp));
                    } else if (cp < 0x800u) {
                        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
                        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                    } else {
                        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
                        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
                        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
                    }
                    break;
                }
                default:
                    err = "Invalid JSON string escape";
                    return false;
                }
            } else {
                out.push_back(c);
            }
        }
        err = "Unterminated JSON string";
        return false;
    }

    bool parse_value(MiniJsonValue& out, std::string& err, int depth) {
        if (depth > 16) {
            err = "JSON nesting too deep";
            return false;
        }
        skip_ws();
        if (pos_ >= src_.size()) {
            err = "Unexpected end of JSON";
            return false;
        }
        const char c = src_[pos_];
        if (c == '"') {
            out = MiniJsonValue{};
            out.kind = MiniJsonValue::Kind::str_v;
            return parse_string(out.sval, err);
        }
        if (c == '{') {
            out = MiniJsonValue{};
            out.kind = MiniJsonValue::Kind::obj_v;
            ++pos_;
            skip_ws();
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                return true;
            }
            while (pos_ < src_.size()) {
                skip_ws();
                std::string k;
                if (!parse_string(k, err)) {
                    return false;
                }
                skip_ws();
                if (pos_ >= src_.size() || src_[pos_] != ':') {
                    err = "Expected ':' in JSON object";
                    return false;
                }
                ++pos_;
                MiniJsonValue v;
                if (!parse_value(v, err, depth + 1)) {
                    return false;
                }
                out.obj[std::move(k)] = std::move(v);
                skip_ws();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                err = "Expected ',' or '}' in JSON object";
                return false;
            }
            err = "Unterminated JSON object";
            return false;
        }
        if (c == '[') {
            out = MiniJsonValue{};
            out.kind = MiniJsonValue::Kind::arr_v;
            ++pos_;
            skip_ws();
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                return true;
            }
            while (pos_ < src_.size()) {
                MiniJsonValue elem;
                if (!parse_value(elem, err, depth + 1)) {
                    return false;
                }
                out.arr.push_back(std::move(elem));
                skip_ws();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                err = "Expected ',' or ']' in JSON array";
                return false;
            }
            err = "Unterminated JSON array";
            return false;
        }
        if (src_.substr(pos_, 4u) == "true") {
            pos_ += 4u;
            out = MiniJsonValue{};
            out.kind = MiniJsonValue::Kind::bool_v;
            out.bval = true;
            return true;
        }
        if (src_.substr(pos_, 5u) == "false") {
            pos_ += 5u;
            out = MiniJsonValue{};
            out.kind = MiniJsonValue::Kind::bool_v;
            out.bval = false;
            return true;
        }
        if (src_.substr(pos_, 4u) == "null") {
            pos_ += 4u;
            out = MiniJsonValue{};
            out.kind = MiniJsonValue::Kind::null_v;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const std::size_t start = pos_;
            while (pos_ < src_.size()) {
                const char nc = src_[pos_];
                if ((nc >= '0' && nc <= '9') || nc == '-' || nc == '+' || nc == '.' || nc == 'e' || nc == 'E') {
                    ++pos_;
                } else {
                    break;
                }
            }
            std::string tmp(src_.substr(start, pos_ - start));
            char* end_p = nullptr;
            const double val = std::strtod(tmp.c_str(), &end_p);
            if (end_p == tmp.c_str() || end_p == nullptr || *end_p != '\0' || !std::isfinite(val)) {
                err = "Invalid JSON number";
                return false;
            }
            out = MiniJsonValue{};
            out.kind = MiniJsonValue::Kind::num_v;
            out.nval = val;
            return true;
        }
        err = "Unexpected token in JSON";
        return false;
    }
};

void append_u32_array(std::ostringstream& os, const std::vector<std::uint32_t>& vec) {
    os << '[';
    for (std::size_t i = 0u; i < vec.size(); ++i) {
        if (i > 0u) os << ',';
        os << vec[i];
    }
    os << ']';
}

void append_u32_2d_array(
    std::ostringstream& os,
    const std::vector<std::uint32_t>& flat,
    std::size_t cols,
    std::size_t bins) {
    os << '[';
    for (std::size_t c = 0u; c < cols; ++c) {
        if (c > 0u) os << ',';
        os << '[';
        const std::size_t base = c * bins;
        for (std::size_t b = 0u; b < bins; ++b) {
            if (b > 0u) os << ',';
            os << flat[base + b];
        }
        os << ']';
    }
    os << ']';
}

double round_to(double v, double scale) noexcept {
    return std::round(v * scale) / scale;
}

void append_scope_metrics_json(
    std::ostringstream& os,
    const std::uint8_t* rgba,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t n_bins = 64u) {
    const std::size_t wf_cols = std::min<std::size_t>(64u, width);
    std::vector<std::uint32_t> r_hist(n_bins, 0u);
    std::vector<std::uint32_t> g_hist(n_bins, 0u);
    std::vector<std::uint32_t> b_hist(n_bins, 0u);
    std::vector<std::uint32_t> luma_hist(n_bins, 0u);
    std::vector<std::uint32_t> luma_wf(wf_cols * n_bins, 0u);
    std::vector<std::uint32_t> r_parade(wf_cols * n_bins, 0u);
    std::vector<std::uint32_t> g_parade(wf_cols * n_bins, 0u);
    std::vector<std::uint32_t> b_parade(wf_cols * n_bins, 0u);

    std::uint32_t bin_map[256]{};
    for (std::uint32_t v = 0u; v < 256u; ++v) {
        const std::uint32_t mapped = (v * n_bins) >> 8u;
        bin_map[v] = (mapped < n_bins) ? mapped : (n_bins - 1u);
    }
    std::vector<std::size_t> col_map(width, 0u);
    for (std::uint32_t x = 0u; x < width; ++x) {
        col_map[x] = (static_cast<std::size_t>(x) * wf_cols) / width;
    }

    std::uint64_t luma_sum = 0u;
    std::uint64_t r_sum = 0u;
    std::uint64_t g_sum = 0u;
    std::uint64_t b_sum = 0u;
    std::uint32_t min_luma_u8 = 255u;
    std::uint32_t max_luma_u8 = 0u;
    std::uint64_t shadow_clip = 0u;
    std::uint64_t highlight_clip = 0u;
    std::uint64_t ch_shadow_crush = 0u;
    std::uint64_t ch_highlight_clip = 0u;

    for (std::uint32_t y = 0u; y < height; ++y) {
        const std::size_t row_base = static_cast<std::size_t>(y) * width * 4u;
        for (std::uint32_t x = 0u; x < width; ++x) {
            const std::size_t off = row_base + static_cast<std::size_t>(x) * 4u;
            const std::uint32_t rv = rgba[off];
            const std::uint32_t gv = rgba[off + 1u];
            const std::uint32_t bv = rgba[off + 2u];

            const std::uint32_t rb = bin_map[rv];
            const std::uint32_t gb = bin_map[gv];
            const std::uint32_t bb = bin_map[bv];
            r_hist[rb] += 1u;
            g_hist[gb] += 1u;
            b_hist[bb] += 1u;

            const std::uint32_t luma_u8 = (218u * rv + 732u * gv + 74u * bv + 512u) >> 10u;
            const std::uint32_t lb = bin_map[luma_u8];
            luma_hist[lb] += 1u;

            const std::size_t col_base = col_map[x] * n_bins;
            luma_wf[col_base + lb] += 1u;
            r_parade[col_base + rb] += 1u;
            g_parade[col_base + gb] += 1u;
            b_parade[col_base + bb] += 1u;

            luma_sum += luma_u8;
            r_sum += rv;
            g_sum += gv;
            b_sum += bv;
            if (luma_u8 < min_luma_u8) min_luma_u8 = luma_u8;
            if (luma_u8 > max_luma_u8) max_luma_u8 = luma_u8;
            if (luma_u8 <= 4u) {
                shadow_clip += 1u;
            } else if (luma_u8 >= 251u) {
                highlight_clip += 1u;
            }
            if (rv <= 4u || gv <= 4u || bv <= 4u) {
                ch_shadow_crush += 1u;
            }
            if (rv >= 251u || gv >= 251u || bv >= 251u) {
                ch_highlight_clip += 1u;
            }
        }
    }

    const std::uint64_t px_count = static_cast<std::uint64_t>(width) * height;
    const double px_d = static_cast<double>(px_count > 0u ? px_count : 1u);
    const double sh_pct = round_to(100.0 * static_cast<double>(shadow_clip) / px_d, 10000.0);
    const double hi_pct = round_to(100.0 * static_cast<double>(highlight_clip) / px_d, 10000.0);

    os << "{\"width\":" << width
       << ",\"height\":" << height
       << ",\"bins\":" << n_bins
       << ",\"pixel_count\":" << px_count
       << ",\"waveform_cols\":" << wf_cols
       << ",\"r_hist\":"; append_u32_array(os, r_hist);
    os << ",\"g_hist\":"; append_u32_array(os, g_hist);
    os << ",\"b_hist\":"; append_u32_array(os, b_hist);
    os << ",\"luma_hist\":"; append_u32_array(os, luma_hist);
    os << ",\"luma_waveform\":"; append_u32_2d_array(os, luma_wf, wf_cols, n_bins);
    os << ",\"r_parade\":"; append_u32_2d_array(os, r_parade, wf_cols, n_bins);
    os << ",\"g_parade\":"; append_u32_2d_array(os, g_parade, wf_cols, n_bins);
    os << ",\"b_parade\":"; append_u32_2d_array(os, b_parade, wf_cols, n_bins);
    os << std::setprecision(10)
       << ",\"avg_luma\":" << round_to(static_cast<double>(luma_sum) / (255.0 * px_d), 1000000.0)
       << ",\"shadow_clip_pct\":" << sh_pct
       << ",\"highlight_clip_pct\":" << hi_pct
       << ",\"shadow_crush_pct\":" << sh_pct
       << ",\"channel_shadow_crush_pct\":" << round_to(100.0 * static_cast<double>(ch_shadow_crush) / px_d, 10000.0)
       << ",\"channel_highlight_clip_pct\":" << round_to(100.0 * static_cast<double>(ch_highlight_clip) / px_d, 10000.0)
       << ",\"min_luma\":" << round_to(static_cast<double>(min_luma_u8) / 255.0, 1000000.0)
       << ",\"max_luma\":" << round_to(static_cast<double>(max_luma_u8) / 255.0, 1000000.0)
       << ",\"mean_rgb\":["
       << round_to(static_cast<double>(r_sum) / (255.0 * px_d), 1000000.0) << ','
       << round_to(static_cast<double>(g_sum) / (255.0 * px_d), 1000000.0) << ','
       << round_to(static_cast<double>(b_sum) / (255.0 * px_d), 1000000.0) << ']'
       << '}';
}

void append_delta_metrics_json(
    std::ostringstream& os,
    const std::uint8_t* classic_rgba,
    const std::uint8_t* hd2d_rgba,
    std::uint32_t width,
    std::uint32_t height) {
    const std::size_t px_count = static_cast<std::size_t>(width) * height;
    std::uint64_t c_luma_sum = 0u;
    std::uint64_t h_luma_sum = 0u;
    std::uint64_t classic_hi_clip = 0u;
    std::uint64_t classic_sh_crush = 0u;
    std::uint64_t hd2d_hi_clip = 0u;
    std::uint64_t hd2d_sh_crush = 0u;
    std::uint64_t hd2d_ch_hi_clip = 0u;
    std::uint64_t hd2d_ch_sh_crush = 0u;
    std::uint64_t sq_diff_sum = 0u;
    std::int32_t max_ch_delta_u8 = 0;
    std::uint64_t changed_pixels = 0u;

    for (std::size_t p = 0u; p < px_count; ++p) {
        const std::size_t off = p * 4u;
        const std::int32_t cr = classic_rgba[off];
        const std::int32_t cg = classic_rgba[off + 1u];
        const std::int32_t cb = classic_rgba[off + 2u];
        const std::int32_t hr = hd2d_rgba[off];
        const std::int32_t hg = hd2d_rgba[off + 1u];
        const std::int32_t hb = hd2d_rgba[off + 2u];

        const std::int32_t c_luma = (218 * cr + 732 * cg + 74 * cb + 512) >> 10;
        const std::int32_t h_luma = (218 * hr + 732 * hg + 74 * hb + 512) >> 10;
        c_luma_sum += static_cast<std::uint64_t>(c_luma);
        h_luma_sum += static_cast<std::uint64_t>(h_luma);

        if (c_luma >= 251) classic_hi_clip += 1u;
        else if (c_luma <= 4) classic_sh_crush += 1u;

        if (h_luma >= 251) hd2d_hi_clip += 1u;
        else if (h_luma <= 4) hd2d_sh_crush += 1u;

        if (hr >= 251 || hg >= 251 || hb >= 251) hd2d_ch_hi_clip += 1u;
        if (hr <= 4 || hg <= 4 || hb <= 4) hd2d_ch_sh_crush += 1u;

        const std::int32_t dr = hr - cr;
        const std::int32_t dg = hg - cg;
        const std::int32_t db = hb - cb;
        sq_diff_sum += static_cast<std::uint64_t>(dr * dr + dg * dg + db * db);
        const std::int32_t adr = (dr < 0) ? -dr : dr;
        const std::int32_t adg = (dg < 0) ? -dg : dg;
        const std::int32_t adb = (db < 0) ? -db : db;
        const std::int32_t px_max = std::max(adr, std::max(adg, adb));
        if (px_max > max_ch_delta_u8) max_ch_delta_u8 = px_max;
        if (px_max > 0) changed_pixels += 1u;
    }

    const double px_d = static_cast<double>(px_count > 0u ? px_count : 1u);
    const double rms_u8 = std::sqrt(static_cast<double>(sq_diff_sum) / (3.0 * px_d));
    const double luma_delta_u8 = (static_cast<double>(h_luma_sum) - static_cast<double>(c_luma_sum)) / px_d;

    os << std::setprecision(10)
       << "{\"width\":" << width
       << ",\"height\":" << height
       << ",\"pixel_count\":" << px_count
       << ",\"highlight_clip_pct\":" << round_to(100.0 * static_cast<double>(hd2d_hi_clip) / px_d, 10000.0)
       << ",\"shadow_crush_pct\":" << round_to(100.0 * static_cast<double>(hd2d_sh_crush) / px_d, 10000.0)
       << ",\"classic_highlight_clip_pct\":" << round_to(100.0 * static_cast<double>(classic_hi_clip) / px_d, 10000.0)
       << ",\"classic_shadow_crush_pct\":" << round_to(100.0 * static_cast<double>(classic_sh_crush) / px_d, 10000.0)
       << ",\"highlight_clip_delta_pct\":" << round_to(100.0 * (static_cast<double>(hd2d_hi_clip) - static_cast<double>(classic_hi_clip)) / px_d, 10000.0)
       << ",\"shadow_crush_delta_pct\":" << round_to(100.0 * (static_cast<double>(hd2d_sh_crush) - static_cast<double>(classic_sh_crush)) / px_d, 10000.0)
       << ",\"channel_highlight_clip_pct\":" << round_to(100.0 * static_cast<double>(hd2d_ch_hi_clip) / px_d, 10000.0)
       << ",\"channel_shadow_crush_pct\":" << round_to(100.0 * static_cast<double>(hd2d_ch_sh_crush) / px_d, 10000.0)
       << ",\"classic_avg_luma\":" << round_to(static_cast<double>(c_luma_sum) / (255.0 * px_d), 1000000.0)
       << ",\"hd2d_avg_luma\":" << round_to(static_cast<double>(h_luma_sum) / (255.0 * px_d), 1000000.0)
       << ",\"mean_luma_delta\":" << round_to(luma_delta_u8 / 255.0, 1000000.0)
       << ",\"mean_luma_delta_pct\":" << round_to(100.0 * luma_delta_u8 / 255.0, 10000.0)
       << ",\"rms_color_diff\":" << round_to(rms_u8 / 255.0, 1000000.0)
       << ",\"rms_color_diff_u8\":" << round_to(rms_u8, 10000.0)
       << ",\"max_channel_delta\":" << round_to(static_cast<double>(max_ch_delta_u8) / 255.0, 1000000.0)
       << ",\"max_channel_delta_u8\":" << max_ch_delta_u8
       << ",\"changed_pixel_pct\":" << round_to(100.0 * static_cast<double>(changed_pixels) / px_d, 10000.0)
       << '}';
}

int run_stdio_server_loop(
    captain::Hd2dToyboxBackend initial_backend,
    std::uint32_t initial_width,
    std::uint32_t initial_height,
    bool default_no_auto_discover) {
    auto renderer = std::make_unique<captain::Hd2dToyboxRenderer>();
    std::string init_err;
    if (!renderer->set_backend(initial_backend, &init_err)) {
        std::cout << "{\"ok\":false,\"error\":" << json_escape_str(init_err) << "}\n" << std::flush;
        return 1;
    }
    if (!renderer->resize(initial_width, initial_height)) {
        std::cout << "{\"ok\":false,\"error\":\"Invalid initial Toybox dimensions\"}\n" << std::flush;
        return 1;
    }

    captain::Hd2dToyboxBackend active_req_backend = initial_backend;
    std::uint32_t cur_w = initial_width;
    std::uint32_t cur_h = initial_height;
    std::uint8_t cur_stage = 0u;
    bool graphics_loaded = false;
    bool cur_no_auto = default_no_auto_discover;
    std::string cur_chr_rom;
    std::string cur_sprite_pack;
    std::string cur_live_snap;
    std::int64_t cur_live_snap_mtime = -1;
    std::string cur_lut_a;
    std::int64_t cur_lut_a_mtime = -1;
    std::string cur_lut_b;
    std::int64_t cur_lut_b_mtime = -1;
    std::string cur_glsl_path;
    std::int64_t cur_glsl_mtime = -1;
    std::string cur_sprite_sig;

    std::string cached_classic_key;
    std::vector<std::uint8_t> cached_classic_rgba;
    std::string cached_hd2d_key;
    std::vector<std::uint8_t> cached_hd2d_rgba;
    std::vector<std::uint8_t> requested_rgba_tmp;

    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        MiniJsonValue req;
        std::string err;
        MiniJsonParser parser(line);
        if (!parser.parse(req, err) || req.kind != MiniJsonValue::Kind::obj_v) {
            std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Invalid JSON request: " + err) << "}\n" << std::flush;
            continue;
        }
        const std::string cmd = req.get_str("cmd");
        if (cmd == "ping") {
            std::cout << "{\"ok\":true,\"pong\":true}\n" << std::flush;
            continue;
        }
        if (cmd == "quit") {
            std::cout << "{\"ok\":true,\"quit\":true}\n" << std::flush;
            return 0;
        }
        if (cmd != "render" && cmd != "pick_focus_uv") {
            std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Unknown stdio command: " + cmd) << "}\n" << std::flush;
            continue;
        }

        // Parse request parameters
        captain::Hd2dToyboxBackend req_backend = active_req_backend;
        if (req.has_key("backend")) {
            if (!captain::parse_hd2d_toybox_backend(req.get_str("backend"), req_backend)) {
                std::cout << "{\"ok\":false,\"error\":\"Invalid backend value\"}\n" << std::flush;
                continue;
            }
        }
        const std::uint32_t req_w = req.has_key("width")
            ? static_cast<std::uint32_t>(std::max(1.0, req.get_num("width", static_cast<double>(cur_w))))
            : cur_w;
        const std::uint32_t req_h = req.has_key("height")
            ? static_cast<std::uint32_t>(std::max(1.0, req.get_num("height", static_cast<double>(cur_h))))
            : cur_h;

        if (req_w != cur_w || req_h != cur_h) {
            if (!renderer->resize(req_w, req_h)) {
                std::cout << "{\"ok\":false,\"error\":\"Invalid Toybox dimensions\"}\n" << std::flush;
                continue;
            }
            cur_w = req_w;
            cur_h = req_h;
            active_req_backend = renderer->requested_backend();
            cached_classic_key.clear();
            cached_hd2d_key.clear();
        }
        if (req_backend != active_req_backend) {
            if (!renderer->set_backend(req_backend, &err)) {
                std::cout << "{\"ok\":false,\"error\":" << json_escape_str(err) << "}\n" << std::flush;
                continue;
            }
            active_req_backend = req_backend;
            cached_classic_key.clear();
            cached_hd2d_key.clear();
        }

        captain::Hd2dToyboxCompareMode compare_mode = captain::Hd2dToyboxCompareMode::slot_a;
        if (req.has_key("compare") &&
            !captain::parse_hd2d_toybox_compare_mode(req.get_str("compare"), compare_mode)) {
            std::cout << "{\"ok\":false,\"error\":\"Invalid compare mode\"}\n" << std::flush;
            continue;
        }
        captain::Hd2dToyboxShowcaseScene showcase_scene = captain::Hd2dToyboxShowcaseScene::dribble;
        const bool scene_explicit = req.has_key("scene");
        if (scene_explicit &&
            !captain::parse_hd2d_toybox_showcase_scene(req.get_str("scene"), showcase_scene)) {
            std::cout << "{\"ok\":false,\"error\":\"Invalid showcase scene\"}\n" << std::flush;
            continue;
        }
        const float split_ratio = static_cast<float>(req.get_num("split_ratio", 0.5));
        const std::uint32_t frame_num = static_cast<std::uint32_t>(std::max(1.0, req.get_num("frame", 1.0)));

        const std::string look_a_path = req.get_str("look_a_path");
        const std::string look_b_path = req.get_str("look_b_path");
        std::string look_a_raw;
        std::string look_b_raw;
        captain::Hd2dToyboxLookSpec look_a = captain::make_default_hd2d_toybox_look();
        if (!look_a_path.empty()) {
            if (!read_text_file(look_a_path, look_a_raw, err) ||
                !captain::parse_hd2d_toybox_look_json(look_a_raw, look_a, &err)) {
                std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Error loading look_a: " + err) << "}\n" << std::flush;
                continue;
            }
        }
        captain::Hd2dToyboxLookSpec look_b = captain::make_preset_hd2d_toybox_look(
            captain::Hd2dToyboxWeatherMood::golden_sunset);
        if (!look_b_path.empty()) {
            if (!read_text_file(look_b_path, look_b_raw, err) ||
                !captain::parse_hd2d_toybox_look_json(look_b_raw, look_b, &err)) {
                std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Error loading look_b: " + err) << "}\n" << std::flush;
                continue;
            }
        }
        if (req.get_bool("pixel_grid", false)) {
            look_a.show_pixel_grid = true;
            look_b.show_pixel_grid = true;
        }
        if (req.get_bool("cutin_overlay", false)) {
            look_a.show_cutin_overlay = true;
            look_b.show_cutin_overlay = true;
        }
        if (req.has_key("camera_view")) {
            captain::Hd2dToyboxCameraView cv{};
            if (!captain::parse_hd2d_toybox_camera_view(req.get_str("camera_view"), cv)) {
                std::cout << "{\"ok\":false,\"error\":\"Invalid camera_view\"}\n" << std::flush;
                continue;
            }
            look_a.camera_view = cv;
            look_b.camera_view = cv;
        }

        renderer->set_look_a(look_a);
        renderer->set_look_b(look_b);
        renderer->set_compare_mode(compare_mode);
        renderer->set_showcase_scene(showcase_scene);
        renderer->set_split_ratio(split_ratio);

        const std::uint8_t req_stage = static_cast<std::uint8_t>(
            std::clamp<int>(static_cast<int>(std::lround(req.get_num("stage", 1.0))), 1, 34));
        if (req_stage != cur_stage) {
            if (!renderer->set_stage(req_stage, &err)) {
                std::cout << "{\"ok\":false,\"error\":" << json_escape_str(err) << "}\n" << std::flush;
                continue;
            }
            cur_stage = req_stage;
            cached_classic_key.clear();
            cached_hd2d_key.clear();
        }

        const bool req_no_auto = req.has_key("no_auto_discover") ? req.get_bool("no_auto_discover") : default_no_auto_discover;
        const std::string req_chr = req.get_str("chr_rom");
        const std::string req_pack = req.get_str("sprite_pack");
        if (!graphics_loaded || req_no_auto != cur_no_auto || req_chr != cur_chr_rom || req_pack != cur_sprite_pack) {
            if (req_no_auto) {
                renderer->clear_classic_graphics();
                if (!req_chr.empty() && !renderer->load_chr_rom_file(req_chr, &err)) {
                    std::cout << "{\"ok\":false,\"error\":" << json_escape_str(err) << "}\n" << std::flush;
                    continue;
                }
                if (!req_pack.empty() && !renderer->load_sprite_pack_path(req_pack, &err)) {
                    std::cout << "{\"ok\":false,\"error\":" << json_escape_str(err) << "}\n" << std::flush;
                    continue;
                }
            } else {
                if (!renderer->discover_and_load_local_graphics(req_chr, req_pack, &err)) {
                    std::cout << "{\"ok\":false,\"error\":" << json_escape_str(err) << "}\n" << std::flush;
                    continue;
                }
            }
            graphics_loaded = true;
            cur_no_auto = req_no_auto;
            cur_chr_rom = req_chr;
            cur_sprite_pack = req_pack;
            cached_classic_key.clear();
            cached_hd2d_key.clear();
        }

        const std::string req_snap = req.get_str("live_scene_snapshot");
        const std::int64_t req_snap_mtime = file_mtime_token(req_snap);
        if (req_snap != cur_live_snap || req_snap_mtime != cur_live_snap_mtime) {
            if (req_snap.empty()) {
                renderer->clear_live_scene_snapshot();
            } else {
                if (!renderer->load_live_scene_snapshot_file(req_snap, &err)) {
                    std::cout << "{\"ok\":false,\"error\":" << json_escape_str(err) << "}\n" << std::flush;
                    continue;
                }
                if (scene_explicit) {
                    renderer->set_showcase_scene(showcase_scene);
                }
                if (req.has_key("stage")) {
                    (void)renderer->set_stage(req_stage, nullptr);
                }
                if (!look_a_path.empty()) {
                    renderer->set_look_a(look_a);
                }
            }
            cur_live_snap = req_snap;
            cur_live_snap_mtime = req_snap_mtime;
            cached_classic_key.clear();
            cached_hd2d_key.clear();
        }

        const std::string lut_override = req.get_str("lut");
        const std::string eff_lut_a = !lut_override.empty() ? lut_override : look_a.lut_cube_path;
        const std::int64_t lut_a_mtime = file_mtime_token(eff_lut_a);
        if (eff_lut_a != cur_lut_a || lut_a_mtime != cur_lut_a_mtime) {
            if (eff_lut_a.empty()) {
                renderer->set_lut_a(nullptr);
            } else {
                captain::Hd2dCubeLut3D lut;
                if (!captain::load_hd2d_cube_lut_file(eff_lut_a, lut, &err)) {
                    std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Error loading LUT: " + err) << "}\n" << std::flush;
                    continue;
                }
                renderer->set_lut_a(&lut);
            }
            cur_lut_a = eff_lut_a;
            cur_lut_a_mtime = lut_a_mtime;
            cached_hd2d_key.clear();
        }

        const std::string eff_lut_b = look_b.lut_cube_path;
        const std::int64_t lut_b_mtime = file_mtime_token(eff_lut_b);
        if (eff_lut_b != cur_lut_b || lut_b_mtime != cur_lut_b_mtime) {
            if (eff_lut_b.empty()) {
                renderer->set_lut_b(nullptr);
            } else {
                captain::Hd2dCubeLut3D lut_b;
                if (!captain::load_hd2d_cube_lut_file(eff_lut_b, lut_b, &err)) {
                    std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Error loading LUT B: " + err) << "}\n" << std::flush;
                    continue;
                }
                renderer->set_lut_b(&lut_b);
            }
            cur_lut_b = eff_lut_b;
            cur_lut_b_mtime = lut_b_mtime;
            cached_hd2d_key.clear();
        }

        std::string active_glsl_path = req.get_str("custom_glsl");
        if (active_glsl_path.empty()) {
            if (compare_mode == captain::Hd2dToyboxCompareMode::slot_b) {
                active_glsl_path = look_b.custom_glsl_path;
            } else if (compare_mode != captain::Hd2dToyboxCompareMode::classic_original &&
                       compare_mode != captain::Hd2dToyboxCompareMode::depth_map) {
                active_glsl_path = look_a.custom_glsl_path;
            }
        }
        const std::int64_t glsl_mtime = file_mtime_token(active_glsl_path);
        if (active_glsl_path != cur_glsl_path || glsl_mtime != cur_glsl_mtime) {
            if (active_glsl_path.empty()) {
                renderer->clear_custom_fragment_shader();
            } else {
                std::string frag_src;
                if (!read_text_file(active_glsl_path, frag_src, err, captain::kHd2dGlMaxShaderBytes) ||
                    !renderer->set_custom_fragment_shader_source(frag_src, &err)) {
                    std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Error loading custom GLSL shader: " + err) << "}\n" << std::flush;
                    continue;
                }
            }
            cur_glsl_path = active_glsl_path;
            cur_glsl_mtime = glsl_mtime;
            cached_hd2d_key.clear();
        }

        // Custom sprite overrides: expect array of {"slot":0,"w":W,"h":H,"path":"..."}
        std::string next_sprite_sig;
        const MiniJsonValue* sprite_arr = req.find("sprite_rgba");
        if (sprite_arr != nullptr && sprite_arr->kind == MiniJsonValue::Kind::arr_v) {
            for (const auto& item : sprite_arr->arr) {
                const auto slot = static_cast<std::size_t>(std::max(0.0, item.get_num("slot", 0.0)));
                const auto sw = static_cast<std::uint32_t>(std::max(0.0, item.get_num("w", 0.0)));
                const auto sh = static_cast<std::uint32_t>(std::max(0.0, item.get_num("h", 0.0)));
                const std::string spath = item.get_str("path");
                next_sprite_sig += std::to_string(slot) + ":" + std::to_string(sw) + "x" +
                    std::to_string(sh) + ":" + spath + ":" + std::to_string(file_mtime_token(spath)) + ";";
            }
        }
        if (next_sprite_sig != cur_sprite_sig) {
            renderer->clear_custom_sprites();
            bool sprite_ok = true;
            if (sprite_arr != nullptr && sprite_arr->kind == MiniJsonValue::Kind::arr_v) {
                for (const auto& item : sprite_arr->arr) {
                    const auto slot = static_cast<std::size_t>(std::max(0.0, item.get_num("slot", 0.0)));
                    const auto sw = static_cast<std::uint32_t>(std::max(0.0, item.get_num("w", 0.0)));
                    const auto sh = static_cast<std::uint32_t>(std::max(0.0, item.get_num("h", 0.0)));
                    const std::string spath = item.get_str("path");
                    std::vector<std::uint8_t> raw;
                    if (!read_raw_bytes(spath, raw, err) ||
                        !renderer->set_custom_sprite_rgba(slot, sw, sh, raw.data(), raw.size())) {
                        std::cout << "{\"ok\":false,\"error\":" << json_escape_str("Error loading sprite override: " + err) << "}\n" << std::flush;
                        sprite_ok = false;
                        break;
                    }
                }
            }
            if (!sprite_ok) {
                cur_sprite_sig.clear();
                continue;
            }
            cur_sprite_sig = next_sprite_sig;
            cached_classic_key.clear();
            cached_hd2d_key.clear();
        }

        const MiniJsonValue* bursts_arr = req.find("bursts");
        if (bursts_arr != nullptr && bursts_arr->kind == MiniJsonValue::Kind::arr_v) {
            for (const auto& b_item : bursts_arr->arr) {
                if (b_item.kind == MiniJsonValue::Kind::str_v) {
                    captain::Hd2dToyboxBurstKind bk{};
                    if (captain::parse_hd2d_toybox_burst_kind(b_item.sval, bk)) {
                        renderer->trigger_particle_burst(bk, 1.0f);
                    }
                }
            }
        }

        renderer->step_frame(frame_num);

        if (cmd == "pick_focus_uv") {
            const float pick_u = std::clamp(static_cast<float>(req.get_num("u", 0.5)), 0.0f, 1.0f);
            const float pick_v = std::clamp(static_cast<float>(req.get_num("v", 0.5)), 0.0f, 1.0f);
            if (!renderer->render_sandbox_frame()) {
                std::cout << "{\"ok\":false,\"error\":\"Toybox frame render failed\"}\n" << std::flush;
                continue;
            }
            const float picked_depth = renderer->sample_scene_depth_at_uv(pick_u, pick_v);
            const auto st = renderer->last_stats();
            char uv_buf[192]{};
            std::snprintf(
                uv_buf,
                sizeof(uv_buf),
                "{\"ok\":true,\"u\":%.6f,\"v\":%.6f,\"depth\":%.6f,\"focal_distance\":%.6f",
                static_cast<double>(pick_u),
                static_cast<double>(pick_v),
                static_cast<double>(picked_depth),
                static_cast<double>(picked_depth));
            std::cout
                << uv_buf
                << ",\"width\":" << st.width
                << ",\"height\":" << st.height
                << ",\"compare_mode\":\"" << captain::to_string(compare_mode) << "\""
                << ",\"showcase_scene\":\"" << captain::to_string(st.showcase_scene) << "\""
                << ",\"camera_view\":\"" << captain::to_string(st.camera_view) << "\""
                << ",\"stage\":" << static_cast<unsigned>(st.stage)
                << ",\"texture_source\":\"" << captain::to_string(st.texture_source) << "\""
                << ",\"chr_tile_count\":" << st.chr_tile_count
                << ",\"pack_sprite_count\":" << st.pack_sprite_count
                << ",\"live_snapshot_active\":" << (st.live_snapshot_active ? "true" : "false")
                << ",\"requested_backend\":\"" << captain::to_string(renderer->requested_backend()) << "\""
                << ",\"active_backend\":\"" << captain::to_string(st.active_backend) << "\""
                << ",\"frame_hash\":" << st.frame_hash_fnv1a << "}\n" << std::flush;
            continue;
        }

        if (!renderer->render_sandbox_frame()) {
            std::cout << "{\"ok\":false,\"error\":\"Toybox frame render failed\"}\n" << std::flush;
            continue;
        }
        const auto st = renderer->last_stats();
        const std::string out_bmp = req.get_str("out_bmp");
        if (!out_bmp.empty()) {
            if (!captain::write_hd2d_toybox_bmp_file(
                    out_bmp,
                    renderer->width(),
                    renderer->height(),
                    renderer->rgba_data(),
                    &err)) {
                std::cout << "{\"ok\":false,\"error\":" << json_escape_str("BMP write failed: " + err) << "}\n" << std::flush;
                continue;
            }
        }

        const bool include_scopes = req.get_bool("include_scopes", false);
        const bool include_delta = req.get_bool("include_delta", false);

        std::ostringstream out_json;
        out_json
            << "{\"ok\":true,\"width\":" << st.width
            << ",\"height\":" << st.height
            << ",\"active_particles\":" << st.active_particles
            << ",\"lut_applied\":" << (st.lut_applied ? "true" : "false")
            << ",\"lut_size\":" << st.lut_size
            << ",\"lut_synthesized\":" << (st.lut_synthesized ? "true" : "false")
            << ",\"shadows_drawn\":" << (st.shadows_drawn ? "true" : "false")
            << ",\"dof_applied\":" << (st.dof_applied ? "true" : "false")
            << ",\"custom_sprite_active\":" << (st.custom_sprite_active ? "true" : "false")
            << ",\"custom_shader_active\":" << (st.custom_shader_active ? "true" : "false")
            << ",\"stage\":" << static_cast<unsigned>(st.stage)
            << ",\"texture_source\":\"" << captain::to_string(st.texture_source) << "\""
            << ",\"chr_tile_count\":" << st.chr_tile_count
            << ",\"pack_sprite_count\":" << st.pack_sprite_count
            << ",\"live_snapshot_active\":" << (st.live_snapshot_active ? "true" : "false")
            << ",\"requested_backend\":\"" << captain::to_string(renderer->requested_backend()) << "\""
            << ",\"active_backend\":\"" << captain::to_string(st.active_backend) << "\""
            << ",\"showcase_scene\":\"" << captain::to_string(st.showcase_scene) << "\""
            << ",\"camera_view\":\"" << captain::to_string(st.camera_view) << "\""
            << ",\"weather_mood\":\"" << captain::to_string(st.weather_mood) << "\""
            << ",\"weather_tod\":\"" << captain::to_weather_tod_string(st.weather_mood) << "\""
            << ",\"frame_hash\":" << st.frame_hash_fnv1a;

        const std::uint8_t* rgba_ptr = renderer->rgba_data();
        const std::size_t rgba_bytes = renderer->rgba_size_bytes();
        if (include_scopes && rgba_ptr != nullptr && rgba_bytes >= static_cast<std::size_t>(st.width) * st.height * 4u) {
            out_json << ",\"scope_metrics\":";
            append_scope_metrics_json(out_json, rgba_ptr, st.width, st.height, 64u);
        }

        if (include_delta && rgba_ptr != nullptr && rgba_bytes >= static_cast<std::size_t>(st.width) * st.height * 4u) {
            requested_rgba_tmp.assign(rgba_ptr, rgba_ptr + rgba_bytes);
            const std::string classic_key =
                std::to_string(static_cast<unsigned>(st.stage)) + "|" +
                std::to_string(static_cast<unsigned>(showcase_scene)) + "|" +
                std::to_string(static_cast<unsigned>(look_a.camera_view)) + "|" +
                std::to_string(frame_num) + "|" +
                std::to_string(st.width) + "x" + std::to_string(st.height) + "|" +
                cur_chr_rom + "|" + cur_sprite_pack + "|" +
                cur_live_snap + ":" + std::to_string(cur_live_snap_mtime) + "|" + cur_sprite_sig;

            if (compare_mode == captain::Hd2dToyboxCompareMode::classic_original) {
                cached_classic_key = classic_key;
                cached_classic_rgba = requested_rgba_tmp;
            } else if (cached_classic_key != classic_key || cached_classic_rgba.size() != rgba_bytes) {
                renderer->set_compare_mode(captain::Hd2dToyboxCompareMode::classic_original);
                if (renderer->render_sandbox_frame() && renderer->rgba_data() != nullptr) {
                    const std::uint8_t* cr = renderer->rgba_data();
                    cached_classic_rgba.assign(cr, cr + rgba_bytes);
                    cached_classic_key = classic_key;
                }
            }

            const bool is_slot_b = (compare_mode == captain::Hd2dToyboxCompareMode::slot_b);
            const captain::Hd2dToyboxCompareMode hd2d_mode = is_slot_b
                ? captain::Hd2dToyboxCompareMode::slot_b
                : captain::Hd2dToyboxCompareMode::slot_a;
            const std::string& active_look_raw = is_slot_b ? look_b_raw : look_a_raw;
            const std::string hd2d_key =
                classic_key + "|" + (is_slot_b ? "B" : "A") + "|" + active_look_raw + "|" +
                cur_lut_a + ":" + std::to_string(cur_lut_a_mtime) + "|" +
                cur_lut_b + ":" + std::to_string(cur_lut_b_mtime) + "|" +
                cur_glsl_path + ":" + std::to_string(cur_glsl_mtime);

            if (compare_mode == captain::Hd2dToyboxCompareMode::slot_a ||
                compare_mode == captain::Hd2dToyboxCompareMode::slot_b) {
                cached_hd2d_key = hd2d_key;
                cached_hd2d_rgba = requested_rgba_tmp;
            } else if (cached_hd2d_key != hd2d_key || cached_hd2d_rgba.size() != rgba_bytes) {
                renderer->set_compare_mode(hd2d_mode);
                if (renderer->render_sandbox_frame() && renderer->rgba_data() != nullptr) {
                    const std::uint8_t* hr = renderer->rgba_data();
                    cached_hd2d_rgba.assign(hr, hr + rgba_bytes);
                    cached_hd2d_key = hd2d_key;
                }
            }
            renderer->set_compare_mode(compare_mode);

            if (cached_classic_rgba.size() == rgba_bytes && cached_hd2d_rgba.size() == rgba_bytes) {
                out_json << ",\"delta_metrics\":";
                append_delta_metrics_json(
                    out_json,
                    cached_classic_rgba.data(),
                    cached_hd2d_rgba.data(),
                    st.width,
                    st.height);
            }
        }

        out_json << "}\n";
        std::cout << out_json.str() << std::flush;
    }
    return 0;
}

void print_usage() {
    std::cout
        << "captain-hd2d-toybox [--self-check | --print-default-json | --print-synth-presets | --print-scenes | --print-weather-moods |\n"
        << "  --render-bmp OUT.bmp [--look A.json] [--look-b B.json] [--lut FILE.cube]\n"
        << "  [--scene dribble|duel_clash|special_shot|ball_flight|keeper_save|goal_celebration|penalty_kick|story_cutscene]\n"
        << "  [--camera-view ct2_eye_level|diorama_3d] [--cutin-overlay]\n"
        << "  [--stage 1..34] [--chr-rom FILE.nes] [--sprite-pack DIR|sprite_pack.json]\n"
        << "  [--live-scene-snapshot SNAPSHOT.json] [--no-auto-discover]\n"
        << "  [--weather-mood afternoon|sunset|night|rain|snow]\n"
        << "  [--export-look-pack DIR] [--import-look-pack DIR]\n"
        << "  [--export-camera-sweep DIR] [--sweep-frames 1..60] [--sweep-fps 24]\n"
        << "  [--sweep-start-tilt DEG] [--sweep-end-tilt DEG] [--sweep-start-fov DEG] [--sweep-end-fov DEG]\n"
        << "  [--sweep-start-focal D] [--sweep-end-focal D] [--sweep-start-dof S] [--sweep-end-dof S]\n"
        << "  [--sweep-start-bloom B] [--sweep-end-bloom B]\n"
        << "  [--export-mood-matrix DIR] [--export-resolve-bundle DIR]\n"
        << "  [--synth-lut-preset classic_neutral|stadium_golden_hour|championship_night|cool_drizzle|retro_crt_warm]\n"
        << "  [--synth-lut-size 17|33] [--synth-lut-title TITLE] [--synth-lut-apply]\n"
        << "  [--synth-lut-lift R G B] [--synth-lut-gamma R G B] [--synth-lut-gain R G B]\n"
        << "  [--synth-lut-contrast C] [--synth-lut-saturation S] [--synth-lut-warmth W] [--synth-lut-rolloff R]\n"
        << "  [--export-cube OUT.cube] [--repo-root DIR] [--print-synth-lut-json]\n"
        << "  [--custom-glsl FILE.frag] [--compare slot_a|slot_b|classic_original|split_wipe|depth_map|side_by_side]\n"
        << "  [--split-ratio 0.5] [--backend auto|cpu|gl33] [--trigger-burst dust|spark|rain|snow]\n"
        << "  [--pick-focus-uv U V] [--pixel-grid] [--frame N] [--width 640] [--height 360]\n"
        << "  [--sprite-rgba SLOT W H RAW_BIN] [--stdio-server]]\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc <= 1) {
            print_usage();
            return 0;
        }
        bool self_check = false;
        bool stdio_server = false;
        bool print_default_json = false;
        bool print_synth_presets = false;
        bool print_scenes = false;
        bool print_weather_moods = false;
        bool print_synth_lut_json = false;
        bool force_pixel_grid = false;
        bool force_cutin_overlay = false;
        bool pick_focus = false;
        bool has_camera_view = false;
        captain::Hd2dToyboxCameraView requested_camera_view = captain::Hd2dToyboxCameraView::ct2_eye_level;
        float pick_u = 0.5f;
        float pick_v = 0.5f;
        std::string render_bmp_path;
        std::string look_a_path;
        std::string look_b_path;
        std::string lut_override_path;
        std::string custom_glsl_override_path;
        std::string export_cube_path;
        std::string export_look_pack_dir;
        std::string import_look_pack_dir;
        std::string export_camera_sweep_dir;
        std::string export_mood_matrix_dir;
        std::string export_resolve_bundle_dir;
        std::string repo_root_override;
        std::string chr_rom_path;
        std::string sprite_pack_path;
        std::string live_snapshot_path;
        bool no_auto_discover = false;
        bool has_stage = false;
        std::uint8_t stage_num = 1u;
        bool scene_explicit = false;
        bool weather_mood_requested = false;
        captain::Hd2dToyboxWeatherMood requested_weather_mood = captain::Hd2dToyboxWeatherMood::clear_day;

        bool sweep_has_frames = false;
        std::uint32_t sweep_frames = 24u;
        bool sweep_has_fps = false;
        float sweep_fps = 24.0f;
        bool sweep_has_start_tilt = false;
        float sweep_start_tilt = 24.0f;
        bool sweep_has_end_tilt = false;
        float sweep_end_tilt = 24.0f;
        bool sweep_has_start_fov = false;
        float sweep_start_fov = 42.0f;
        bool sweep_has_end_fov = false;
        float sweep_end_fov = 42.0f;
        bool sweep_has_start_height = false;
        float sweep_start_height = 1.25f;
        bool sweep_has_end_height = false;
        float sweep_end_height = 1.25f;
        bool sweep_has_start_zoom = false;
        float sweep_start_zoom = 1.0f;
        bool sweep_has_end_zoom = false;
        float sweep_end_zoom = 1.0f;
        bool sweep_has_start_focal = false;
        float sweep_start_focal = 0.52f;
        bool sweep_has_end_focal = false;
        float sweep_end_focal = 0.52f;
        bool sweep_has_start_dof = false;
        float sweep_start_dof = 0.42f;
        bool sweep_has_end_dof = false;
        float sweep_end_dof = 0.42f;
        bool sweep_has_start_bloom = false;
        float sweep_start_bloom = 0.32f;
        bool sweep_has_end_bloom = false;
        float sweep_end_bloom = 0.32f;

        bool synth_requested = false;
        bool synth_apply_requested = false;
        bool synth_has_title = false;
        bool synth_has_lift = false;
        bool synth_has_gamma = false;
        bool synth_has_gain = false;
        bool synth_has_contrast = false;
        bool synth_has_saturation = false;
        bool synth_has_warmth = false;
        bool synth_has_rolloff = false;
        captain::Hd2dCubeLutMoodPreset synth_preset = captain::Hd2dCubeLutMoodPreset::classic_neutral;
        std::uint32_t synth_size = 17u;
        std::string synth_title;
        captain::Hd2dCubeLutRgb synth_lift{0.0f, 0.0f, 0.0f};
        captain::Hd2dCubeLutRgb synth_gamma{1.0f, 1.0f, 1.0f};
        captain::Hd2dCubeLutRgb synth_gain{1.0f, 1.0f, 1.0f};
        float synth_contrast = 1.0f;
        float synth_saturation = 1.0f;
        float synth_warmth = 0.0f;
        float synth_rolloff = 0.0f;

        captain::Hd2dToyboxCompareMode compare_mode = captain::Hd2dToyboxCompareMode::slot_a;
        captain::Hd2dToyboxShowcaseScene showcase_scene = captain::Hd2dToyboxShowcaseScene::dribble;
        captain::Hd2dToyboxBackend backend = captain::Hd2dToyboxBackend::auto_detect;
        float split_ratio = 0.5f;
        std::uint32_t frame_num = 1u;
        std::uint32_t width = 640u;
        std::uint32_t height = 360u;
        std::vector<captain::Hd2dToyboxBurstKind> bursts;
        struct SpriteArg {
            std::size_t slot = 0u;
            std::uint32_t w = 0u;
            std::uint32_t h = 0u;
            std::string bin_path{};
        };
        std::vector<SpriteArg> sprite_args;

        for (int i = 1; i < argc;) {
            const std::string_view opt = argv[i++];
            if (opt == "--self-check") {
                self_check = true;
            } else if (opt == "--stdio-server") {
                stdio_server = true;
            } else if (opt == "--print-default-json") {
                print_default_json = true;
            } else if (opt == "--print-synth-presets") {
                print_synth_presets = true;
            } else if (opt == "--print-scenes") {
                print_scenes = true;
            } else if (opt == "--print-weather-moods") {
                print_weather_moods = true;
            } else if (opt == "--print-synth-lut-json") {
                print_synth_lut_json = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-apply") {
                synth_apply_requested = true;
                synth_requested = true;
            } else if (opt == "--help" || opt == "-h") {
                print_usage();
                return 0;
            } else if (opt == "--render-bmp" && i < argc) {
                render_bmp_path = argv[i++];
            } else if (opt == "--look" && i < argc) {
                look_a_path = argv[i++];
            } else if (opt == "--look-b" && i < argc) {
                look_b_path = argv[i++];
            } else if (opt == "--lut" && i < argc) {
                lut_override_path = argv[i++];
            } else if (opt == "--export-cube" && i < argc) {
                export_cube_path = argv[i++];
            } else if (opt == "--export-look-pack" && i < argc) {
                export_look_pack_dir = argv[i++];
            } else if (opt == "--import-look-pack" && i < argc) {
                import_look_pack_dir = argv[i++];
            } else if (opt == "--export-camera-sweep" && i < argc) {
                export_camera_sweep_dir = argv[i++];
            } else if (opt == "--export-mood-matrix" && i < argc) {
                export_mood_matrix_dir = argv[i++];
            } else if (opt == "--export-resolve-bundle" && i < argc) {
                export_resolve_bundle_dir = argv[i++];
            } else if (opt == "--sweep-frames" && i < argc) {
                if (!parse_strict_u32(argv[i++], sweep_frames) ||
                    sweep_frames == 0u ||
                    sweep_frames > captain::kHd2dToyboxMaxSweepFrames) {
                    std::cerr << "Invalid --sweep-frames value (expected 1..60)\n";
                    return 2;
                }
                sweep_has_frames = true;
            } else if (opt == "--sweep-fps" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_fps) || sweep_fps <= 0.0f) {
                    std::cerr << "Invalid --sweep-fps value\n";
                    return 2;
                }
                sweep_has_fps = true;
            } else if (opt == "--sweep-start-tilt" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_start_tilt)) { std::cerr << "Invalid --sweep-start-tilt\n"; return 2; }
                sweep_has_start_tilt = true;
            } else if (opt == "--sweep-end-tilt" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_end_tilt)) { std::cerr << "Invalid --sweep-end-tilt\n"; return 2; }
                sweep_has_end_tilt = true;
            } else if (opt == "--sweep-start-fov" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_start_fov)) { std::cerr << "Invalid --sweep-start-fov\n"; return 2; }
                sweep_has_start_fov = true;
            } else if (opt == "--sweep-end-fov" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_end_fov)) { std::cerr << "Invalid --sweep-end-fov\n"; return 2; }
                sweep_has_end_fov = true;
            } else if (opt == "--sweep-start-height" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_start_height)) { std::cerr << "Invalid --sweep-start-height\n"; return 2; }
                sweep_has_start_height = true;
            } else if (opt == "--sweep-end-height" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_end_height)) { std::cerr << "Invalid --sweep-end-height\n"; return 2; }
                sweep_has_end_height = true;
            } else if (opt == "--sweep-start-zoom" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_start_zoom)) { std::cerr << "Invalid --sweep-start-zoom\n"; return 2; }
                sweep_has_start_zoom = true;
            } else if (opt == "--sweep-end-zoom" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_end_zoom)) { std::cerr << "Invalid --sweep-end-zoom\n"; return 2; }
                sweep_has_end_zoom = true;
            } else if (opt == "--sweep-start-focal" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_start_focal)) { std::cerr << "Invalid --sweep-start-focal\n"; return 2; }
                sweep_has_start_focal = true;
            } else if (opt == "--sweep-end-focal" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_end_focal)) { std::cerr << "Invalid --sweep-end-focal\n"; return 2; }
                sweep_has_end_focal = true;
            } else if (opt == "--sweep-start-dof" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_start_dof)) { std::cerr << "Invalid --sweep-start-dof\n"; return 2; }
                sweep_has_start_dof = true;
            } else if (opt == "--sweep-end-dof" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_end_dof)) { std::cerr << "Invalid --sweep-end-dof\n"; return 2; }
                sweep_has_end_dof = true;
            } else if (opt == "--sweep-start-bloom" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_start_bloom)) { std::cerr << "Invalid --sweep-start-bloom\n"; return 2; }
                sweep_has_start_bloom = true;
            } else if (opt == "--sweep-end-bloom" && i < argc) {
                if (!parse_strict_float(argv[i++], sweep_end_bloom)) { std::cerr << "Invalid --sweep-end-bloom\n"; return 2; }
                sweep_has_end_bloom = true;
            } else if (opt == "--weather-mood" && i < argc) {
                if (!captain::parse_hd2d_toybox_weather_mood(argv[i++], requested_weather_mood)) {
                    std::cerr << "Invalid --weather-mood value (expected afternoon|sunset|night|rain|snow)\n";
                    return 2;
                }
                weather_mood_requested = true;
            } else if (opt == "--repo-root" && i < argc) {
                repo_root_override = argv[i++];
            } else if (opt == "--synth-lut-preset" && i < argc) {
                if (!captain::parse_hd2d_cube_lut_mood_preset(argv[i++], synth_preset)) {
                    std::cerr << "Invalid --synth-lut-preset value\n";
                    return 2;
                }
                synth_requested = true;
            } else if (opt == "--synth-lut-size" && i < argc) {
                if (!parse_strict_u32(argv[i++], synth_size) ||
                    synth_size < captain::kHd2dCubeLutMinSize ||
                    synth_size > captain::kHd2dCubeLutMaxSize) {
                    std::cerr << "Invalid --synth-lut-size (expected 2..65, e.g. 17 or 33)\n";
                    return 2;
                }
                synth_requested = true;
            } else if (opt == "--synth-lut-title" && i < argc) {
                synth_title = argv[i++];
                synth_has_title = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-lift" && i + 2 < argc) {
                if (!parse_strict_float(argv[i], synth_lift.r) ||
                    !parse_strict_float(argv[i + 1], synth_lift.g) ||
                    !parse_strict_float(argv[i + 2], synth_lift.b)) {
                    std::cerr << "Invalid --synth-lut-lift RGB values\n";
                    return 2;
                }
                i += 3;
                synth_has_lift = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-gamma" && i + 2 < argc) {
                if (!parse_strict_float(argv[i], synth_gamma.r) ||
                    !parse_strict_float(argv[i + 1], synth_gamma.g) ||
                    !parse_strict_float(argv[i + 2], synth_gamma.b)) {
                    std::cerr << "Invalid --synth-lut-gamma RGB values\n";
                    return 2;
                }
                i += 3;
                synth_has_gamma = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-gain" && i + 2 < argc) {
                if (!parse_strict_float(argv[i], synth_gain.r) ||
                    !parse_strict_float(argv[i + 1], synth_gain.g) ||
                    !parse_strict_float(argv[i + 2], synth_gain.b)) {
                    std::cerr << "Invalid --synth-lut-gain RGB values\n";
                    return 2;
                }
                i += 3;
                synth_has_gain = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-contrast" && i < argc) {
                if (!parse_strict_float(argv[i++], synth_contrast)) {
                    std::cerr << "Invalid --synth-lut-contrast value\n";
                    return 2;
                }
                synth_has_contrast = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-saturation" && i < argc) {
                if (!parse_strict_float(argv[i++], synth_saturation)) {
                    std::cerr << "Invalid --synth-lut-saturation value\n";
                    return 2;
                }
                synth_has_saturation = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-warmth" && i < argc) {
                if (!parse_strict_float(argv[i++], synth_warmth)) {
                    std::cerr << "Invalid --synth-lut-warmth value\n";
                    return 2;
                }
                synth_has_warmth = true;
                synth_requested = true;
            } else if (opt == "--synth-lut-rolloff" && i < argc) {
                if (!parse_strict_float(argv[i++], synth_rolloff)) {
                    std::cerr << "Invalid --synth-lut-rolloff value\n";
                    return 2;
                }
                synth_has_rolloff = true;
                synth_requested = true;
            } else if (opt == "--custom-glsl" && i < argc) {
                custom_glsl_override_path = argv[i++];
            } else if (opt == "--compare" && i < argc) {
                if (!captain::parse_hd2d_toybox_compare_mode(argv[i++], compare_mode)) {
                    std::cerr << "Invalid --compare value\n";
                    return 2;
                }
            } else if (opt == "--scene" && i < argc) {
                if (!captain::parse_hd2d_toybox_showcase_scene(argv[i++], showcase_scene)) {
                    std::cerr << "Invalid --scene value (expected dribble|duel_clash|special_shot|ball_flight|keeper_save|goal_celebration|penalty_kick|story_cutscene)\n";
                    return 2;
                }
                scene_explicit = true;
            } else if (opt == "--camera-view" && i < argc) {
                if (!captain::parse_hd2d_toybox_camera_view(argv[i++], requested_camera_view)) {
                    std::cerr << "Invalid --camera-view value (expected ct2_eye_level|diorama_3d)\n";
                    return 2;
                }
                has_camera_view = true;
            } else if (opt == "--cutin-overlay") {
                force_cutin_overlay = true;
            } else if (opt == "--stage" && i < argc) {
                std::uint32_t st_val = 0u;
                if (!parse_strict_u32(argv[i++], st_val) ||
                    st_val < captain::kHd2dToyboxMinStage ||
                    st_val > captain::kHd2dToyboxMaxStage) {
                    std::cerr << "Invalid --stage value (expected 1..34)\n";
                    return 2;
                }
                stage_num = static_cast<std::uint8_t>(st_val);
                has_stage = true;
            } else if (opt == "--chr-rom" && i < argc) {
                chr_rom_path = argv[i++];
            } else if (opt == "--sprite-pack" && i < argc) {
                sprite_pack_path = argv[i++];
            } else if (opt == "--live-scene-snapshot" && i < argc) {
                live_snapshot_path = argv[i++];
            } else if (opt == "--no-auto-discover") {
                no_auto_discover = true;
            } else if (opt == "--backend" && i < argc) {
                if (!captain::parse_hd2d_toybox_backend(argv[i++], backend)) {
                    std::cerr << "Invalid --backend value (expected auto|cpu|gl33)\n";
                    return 2;
                }
            } else if (opt == "--split-ratio" && i < argc) {
                split_ratio = std::strtof(argv[i++], nullptr);
            } else if (opt == "--frame" && i < argc) {
                frame_num = static_cast<std::uint32_t>(std::strtoul(argv[i++], nullptr, 10));
            } else if (opt == "--width" && i < argc) {
                width = static_cast<std::uint32_t>(std::strtoul(argv[i++], nullptr, 10));
            } else if (opt == "--height" && i < argc) {
                height = static_cast<std::uint32_t>(std::strtoul(argv[i++], nullptr, 10));
            } else if (opt == "--pixel-grid") {
                force_pixel_grid = true;
            } else if (opt == "--pick-focus-uv" && i + 1 < argc) {
                float u_val = 0.0f;
                float v_val = 0.0f;
                if (!parse_strict_float(argv[i], u_val) || !parse_strict_float(argv[i + 1], v_val)) {
                    std::cerr << "Invalid --pick-focus-uv coordinates\n";
                    return 2;
                }
                i += 2;
                pick_focus = true;
                pick_u = std::clamp(u_val, 0.0f, 1.0f);
                pick_v = std::clamp(v_val, 0.0f, 1.0f);
            } else if (opt == "--trigger-burst" && i < argc) {
                captain::Hd2dToyboxBurstKind b{};
                if (!captain::parse_hd2d_toybox_burst_kind(argv[i++], b)) {
                    std::cerr << "Invalid --trigger-burst value\n";
                    return 2;
                }
                bursts.push_back(b);
            } else if (opt == "--sprite-rgba" && i + 3 < argc) {
                SpriteArg sa{};
                sa.slot = static_cast<std::size_t>(std::strtoul(argv[i++], nullptr, 10));
                sa.w = static_cast<std::uint32_t>(std::strtoul(argv[i++], nullptr, 10));
                sa.h = static_cast<std::uint32_t>(std::strtoul(argv[i++], nullptr, 10));
                sa.bin_path = argv[i++];
                sprite_args.push_back(std::move(sa));
            } else {
                std::cerr << "Unknown or incomplete option: " << opt << '\n';
                return 2;
            }
        }

        if (self_check) {
            std::cout << captain::run_hd2d_toybox_self_check_json() << '\n';
            return 0;
        }
        if (stdio_server) {
            return run_stdio_server_loop(backend, width, height, no_auto_discover);
        }
        if (print_default_json) {
            std::cout << captain::serialize_hd2d_toybox_look_json(captain::make_default_hd2d_toybox_look()) << '\n';
            return 0;
        }
        if (print_synth_presets) {
            std::cout << "{\"schema\":\"captain.hd2d.cube_lut_synth_presets.v1\",\"presets\":[";
            bool first_p = true;
            for (const auto p : {
                     captain::Hd2dCubeLutMoodPreset::classic_neutral,
                     captain::Hd2dCubeLutMoodPreset::stadium_golden_hour,
                     captain::Hd2dCubeLutMoodPreset::championship_night,
                     captain::Hd2dCubeLutMoodPreset::cool_drizzle,
                     captain::Hd2dCubeLutMoodPreset::retro_crt_warm}) {
                if (!first_p) {
                    std::cout << ',';
                }
                first_p = false;
                std::cout << captain::serialize_hd2d_cube_lut_synth_params_json(
                    captain::make_preset_cube_lut_synth_params(p, synth_size));
            }
            std::cout << "]}\n";
            return 0;
        }
        if (print_scenes) {
            std::cout << captain::serialize_hd2d_toybox_scenes_json() << '\n';
            return 0;
        }
        if (print_weather_moods) {
            std::cout << captain::serialize_hd2d_toybox_weather_moods_json() << '\n';
            return 0;
        }

        captain::Hd2dCubeLutSynthParams synth_params =
            captain::make_preset_cube_lut_synth_params(synth_preset, synth_size);
        if (synth_has_title) { synth_params.title = synth_title; }
        if (synth_has_lift) { synth_params.lift = synth_lift; }
        if (synth_has_gamma) { synth_params.gamma = synth_gamma; }
        if (synth_has_gain) { synth_params.gain = synth_gain; }
        if (synth_has_contrast) { synth_params.contrast = synth_contrast; }
        if (synth_has_saturation) { synth_params.saturation = synth_saturation; }
        if (synth_has_warmth) { synth_params.warmth = synth_warmth; }
        if (synth_has_rolloff) { synth_params.highlight_rolloff = synth_rolloff; }
        captain::clamp_hd2d_cube_lut_synth_params(synth_params);

        std::string err;
        if ((!export_cube_path.empty() || print_synth_lut_json) &&
            render_bmp_path.empty() &&
            !pick_focus &&
            !synth_apply_requested) {
            captain::Hd2dCubeLut3D lut{};
            if (!lut_override_path.empty() && !synth_requested) {
                if (!captain::load_hd2d_cube_lut_file(lut_override_path, lut, &err)) {
                    std::cerr << "Error loading LUT: " << err << '\n';
                    return 1;
                }
            } else {
                if (!captain::synthesize_hd2d_cube_lut_into(synth_params, lut, &err)) {
                    std::cerr << "Error synthesizing LUT: " << err << '\n';
                    return 1;
                }
            }
            if (!export_cube_path.empty()) {
                if (!captain::save_hd2d_cube_lut_file(export_cube_path, lut, &err, repo_root_override)) {
                    std::cerr << "Error exporting .cube LUT: " << err << '\n';
                    return 1;
                }
            }
            std::cout
                << "{\"ok\":true,\"size\":" << lut.size
                << ",\"entries_count\":" << lut.entries.size()
                << ",\"lut_digest\":\"" << hex_u64(fnv1a_lut_digest(lut)) << "\""
                << ",\"synth\":" << captain::serialize_hd2d_cube_lut_synth_params_json(synth_params);
            if (!export_cube_path.empty()) {
                std::cout << ",\"exported_cube\":" << json_escape_str(export_cube_path);
            }
            std::cout << "}\n";
            return 0;
        }

        auto renderer = std::make_unique<captain::Hd2dToyboxRenderer>();
        if (!renderer->set_backend(backend, &err)) {
            std::cerr << "Backend initialization failed: " << err << '\n';
            return 1;
        }
        if (!renderer->resize(width, height)) {
            std::cerr << "Invalid Toybox dimensions\n";
            return 1;
        }
        captain::Hd2dToyboxLookSpec look_a = captain::make_default_hd2d_toybox_look();
        if (!look_a_path.empty()) {
            std::string raw;
            if (!read_text_file(look_a_path, raw, err) ||
                !captain::parse_hd2d_toybox_look_json(raw, look_a, &err)) {
                std::cerr << "Error loading --look: " << err << '\n';
                return 1;
            }
        }
        captain::Hd2dToyboxLookSpec look_b = captain::make_preset_hd2d_toybox_look(
            captain::Hd2dToyboxWeatherMood::golden_sunset);
        if (!look_b_path.empty()) {
            std::string raw;
            if (!read_text_file(look_b_path, raw, err) ||
                !captain::parse_hd2d_toybox_look_json(raw, look_b, &err)) {
                std::cerr << "Error loading --look-b: " << err << '\n';
                return 1;
            }
        }

        if (force_pixel_grid) {
            look_a.show_pixel_grid = true;
            look_b.show_pixel_grid = true;
        }
        if (force_cutin_overlay) {
            look_a.show_cutin_overlay = true;
            look_b.show_cutin_overlay = true;
        }
        if (has_camera_view) {
            look_a.camera_view = requested_camera_view;
            look_b.camera_view = requested_camera_view;
        }
        renderer->set_look_a(look_a);
        renderer->set_look_b(look_b);
        renderer->set_compare_mode(compare_mode);
        renderer->set_showcase_scene(showcase_scene);
        renderer->set_split_ratio(split_ratio);

        if (has_stage && !renderer->set_stage(stage_num, &err)) {
            std::cerr << "Error setting --stage: " << err << '\n';
            return 1;
        }
        if (no_auto_discover) {
            if (!chr_rom_path.empty() && !renderer->load_chr_rom_file(chr_rom_path, &err)) {
                std::cerr << "Error loading --chr-rom: " << err << '\n';
                return 1;
            }
            if (!sprite_pack_path.empty() && !renderer->load_sprite_pack_path(sprite_pack_path, &err)) {
                std::cerr << "Error loading --sprite-pack: " << err << '\n';
                return 1;
            }
        } else {
            if (!renderer->discover_and_load_local_graphics(chr_rom_path, sprite_pack_path, &err)) {
                std::cerr << "Error loading classic graphics sources: " << err << '\n';
                return 1;
            }
        }
        if (!live_snapshot_path.empty()) {
            if (!renderer->load_live_scene_snapshot_file(live_snapshot_path, &err)) {
                std::cerr << "Error loading --live-scene-snapshot: " << err << '\n';
                return 1;
            }
            if (scene_explicit) {
                renderer->set_showcase_scene(showcase_scene);
            }
            if (has_stage && !renderer->set_stage(stage_num, &err)) {
                std::cerr << "Error setting --stage: " << err << '\n';
                return 1;
            }
            if (!look_a_path.empty()) {
                renderer->set_look_a(look_a);
            }
        }

        if (weather_mood_requested) {
            const bool apply_mood_lut = !synth_requested && lut_override_path.empty() && look_a.lut_cube_path.empty();
            if (!renderer->set_weather_mood_preset(requested_weather_mood, apply_mood_lut, &err)) {
                std::cerr << "Error applying --weather-mood: " << err << '\n';
                return 1;
            }
            look_a = renderer->look_a();
        }

        if (synth_requested) {
            if (!renderer->set_synthesized_lut_a(synth_params, &err)) {
                std::cerr << "Error synthesizing LUT: " << err << '\n';
                return 1;
            }
        } else {
            const std::string& lut_path_a = !lut_override_path.empty() ? lut_override_path : look_a.lut_cube_path;
            if (!lut_path_a.empty()) {
                captain::Hd2dCubeLut3D lut;
                if (!captain::load_hd2d_cube_lut_file(lut_path_a, lut, &err)) {
                    std::cerr << "Error loading LUT: " << err << '\n';
                    return 1;
                }
                renderer->set_lut_a(&lut);
            }
        }
        if (!look_b.lut_cube_path.empty()) {
            captain::Hd2dCubeLut3D lut_b;
            if (!captain::load_hd2d_cube_lut_file(look_b.lut_cube_path, lut_b, &err)) {
                std::cerr << "Error loading LUT B: " << err << '\n';
                return 1;
            }
            renderer->set_lut_b(&lut_b);
        }

        bool has_imported_pack = false;
        captain::Hd2dToyboxLookPackResult imported_pack{};
        if (!import_look_pack_dir.empty()) {
            if (!renderer->import_look_pack(0u, import_look_pack_dir, &err, &imported_pack)) {
                std::cerr << "Error importing Look Pack: " << err << '\n';
                return 1;
            }
            look_a = renderer->look_a();
            has_imported_pack = true;
        }
        if (has_camera_view) {
            renderer->set_camera_view(requested_camera_view);
            look_a = renderer->look_a();
            look_b = renderer->look_b();
        }
        if (force_cutin_overlay) {
            look_a.show_cutin_overlay = true;
            look_b.show_cutin_overlay = true;
            renderer->set_look_a(look_a);
            renderer->set_look_b(look_b);
        }

        bool has_exported_pack = false;
        captain::Hd2dToyboxLookPackResult exported_pack{};
        if (!export_look_pack_dir.empty()) {
            if (!renderer->export_look_pack(0u, export_look_pack_dir, &err, repo_root_override, &exported_pack)) {
                std::cerr << "Error exporting Look Pack: " << err << '\n';
                return 1;
            }
            has_exported_pack = true;
            if (render_bmp_path.empty() && !pick_focus && export_cube_path.empty()) {
                std::cout
                    << "{\"ok\":true,\"action\":\"export_look_pack\""
                    << ",\"pack_dir\":" << json_escape_str(exported_pack.pack_dir)
                    << ",\"weather_mood\":\"" << captain::to_string(exported_pack.look.weather_mood) << "\""
                    << ",\"weather_tod\":\"" << captain::to_weather_tod_string(exported_pack.look.weather_mood) << "\""
                    << ",\"lut_size\":" << exported_pack.lut.size
                    << ",\"lut_digest\":\"" << hex_u64(fnv1a_lut_digest(exported_pack.lut)) << "\""
                    << ",\"files\":{\"look_preset\":" << json_escape_str(exported_pack.look_preset_path)
                    << ",\"cube\":" << json_escape_str(exported_pack.cube_path)
                    << ",\"cdl\":" << json_escape_str(exported_pack.cdl_path)
                    << "}}\n";
                return 0;
            }
        }
        if (!export_cube_path.empty()) {
            if (!renderer->export_active_lut_cube(0u, export_cube_path, &err, repo_root_override)) {
                std::cerr << "Error exporting .cube LUT: " << err << '\n';
                return 1;
            }
        }

        std::string active_glsl_path = custom_glsl_override_path;
        if (active_glsl_path.empty()) {
            if (compare_mode == captain::Hd2dToyboxCompareMode::slot_b) {
                active_glsl_path = look_b.custom_glsl_path;
            } else if (compare_mode != captain::Hd2dToyboxCompareMode::classic_original &&
                       compare_mode != captain::Hd2dToyboxCompareMode::depth_map) {
                active_glsl_path = look_a.custom_glsl_path;
            }
        }
        if (!active_glsl_path.empty()) {
            std::string frag_src;
            if (!read_text_file(active_glsl_path, frag_src, err, captain::kHd2dGlMaxShaderBytes) ||
                !renderer->set_custom_fragment_shader_source(frag_src, &err)) {
                std::cerr << "Error loading custom GLSL shader: " << err << '\n';
                return 1;
            }
        }

        for (const auto& sa : sprite_args) {
            std::vector<std::uint8_t> raw;
            if (!read_raw_bytes(sa.bin_path, raw, err) ||
                !renderer->set_custom_sprite_rgba(sa.slot, sa.w, sa.h, raw.data(), raw.size())) {
                std::cerr << "Error loading sprite override: " << err << '\n';
                return 1;
            }
        }

        for (const auto b : bursts) {
            renderer->trigger_particle_burst(b, 1.0f);
        }

        if (!export_camera_sweep_dir.empty()) {
            const auto& base_for_sweep =
                (compare_mode == captain::Hd2dToyboxCompareMode::slot_b) ? renderer->look_b() : renderer->look_a();
            captain::Hd2dToyboxCameraSweepSpec sweep_spec =
                captain::make_default_hd2d_toybox_camera_sweep(base_for_sweep);
            if (sweep_has_frames) { sweep_spec.frame_count = sweep_frames; }
            sweep_spec.start_frame_num = std::max(1u, frame_num);
            if (sweep_has_fps) { sweep_spec.fps = sweep_fps; }
            if (sweep_has_start_tilt) { sweep_spec.start.tilt_deg = sweep_start_tilt; }
            if (sweep_has_end_tilt) { sweep_spec.end.tilt_deg = sweep_end_tilt; }
            if (sweep_has_start_fov) { sweep_spec.start.fov_deg = sweep_start_fov; }
            if (sweep_has_end_fov) { sweep_spec.end.fov_deg = sweep_end_fov; }
            if (sweep_has_start_height) { sweep_spec.start.camera_height = sweep_start_height; }
            if (sweep_has_end_height) { sweep_spec.end.camera_height = sweep_end_height; }
            if (sweep_has_start_zoom) { sweep_spec.start.zoom = sweep_start_zoom; }
            if (sweep_has_end_zoom) { sweep_spec.end.zoom = sweep_end_zoom; }
            if (sweep_has_start_focal) { sweep_spec.start.focal_distance = sweep_start_focal; }
            if (sweep_has_end_focal) { sweep_spec.end.focal_distance = sweep_end_focal; }
            if (sweep_has_start_dof) { sweep_spec.start.aperture_blur = sweep_start_dof; }
            if (sweep_has_end_dof) { sweep_spec.end.aperture_blur = sweep_end_dof; }
            if (sweep_has_start_bloom) { sweep_spec.start.bloom_intensity = sweep_start_bloom; }
            if (sweep_has_end_bloom) { sweep_spec.end.bloom_intensity = sweep_end_bloom; }
            captain::clamp_hd2d_toybox_camera_sweep_spec(sweep_spec);

            captain::Hd2dToyboxCameraSweepResult sweep_res{};
            if (!renderer->export_camera_sweep(
                    export_camera_sweep_dir,
                    sweep_spec,
                    &sweep_res,
                    &err,
                    repo_root_override)) {
                std::cerr << "Error exporting camera sweep: " << err << '\n';
                return 1;
            }
            if (render_bmp_path.empty() && !pick_focus && export_mood_matrix_dir.empty()) {
                const std::uint64_t h0 = sweep_res.frames.empty() ? 0u : sweep_res.frames.front().frame_hash_fnv1a;
                const std::uint64_t h1 = sweep_res.frames.empty() ? 0u : sweep_res.frames.back().frame_hash_fnv1a;
                std::cout
                    << "{\"ok\":true,\"action\":\"export_camera_sweep\""
                    << ",\"output_dir\":" << json_escape_str(sweep_res.output_dir)
                    << ",\"manifest_path\":" << json_escape_str(sweep_res.manifest_path)
                    << ",\"frame_count\":" << sweep_res.frame_count
                    << ",\"width\":" << sweep_res.width
                    << ",\"height\":" << sweep_res.height
                    << ",\"showcase_scene\":\"" << captain::to_string(sweep_res.showcase_scene) << "\""
                    << ",\"weather_mood\":\"" << captain::to_string(sweep_res.weather_mood) << "\""
                    << ",\"weather_tod\":\"" << captain::to_weather_tod_string(sweep_res.weather_mood) << "\""
                    << ",\"active_backend\":\"" << captain::to_string(sweep_res.active_backend) << "\""
                    << ",\"first_frame_hash\":" << h0
                    << ",\"last_frame_hash\":" << h1
                    << "}\n";
                return 0;
            }
        }

        if (!export_mood_matrix_dir.empty()) {
            captain::Hd2dToyboxMoodMatrixResult matrix_res{};
            if (!renderer->export_mood_matrix(
                    export_mood_matrix_dir,
                    std::max(1u, frame_num),
                    &matrix_res,
                    &err,
                    repo_root_override)) {
                std::cerr << "Error exporting 5-mood matrix: " << err << '\n';
                return 1;
            }
            if (render_bmp_path.empty() && !pick_focus) {
                std::cout
                    << "{\"ok\":true,\"action\":\"export_mood_matrix\""
                    << ",\"output_dir\":" << json_escape_str(matrix_res.output_dir)
                    << ",\"manifest_path\":" << json_escape_str(matrix_res.manifest_path)
                    << ",\"mood_count\":" << matrix_res.entries.size()
                    << ",\"width\":" << matrix_res.width
                    << ",\"height\":" << matrix_res.height
                    << ",\"showcase_scene\":\"" << captain::to_string(matrix_res.showcase_scene) << "\""
                    << ",\"active_backend\":\"" << captain::to_string(matrix_res.active_backend) << "\""
                    << ",\"moods\":[";
                for (std::size_t mi = 0u; mi < matrix_res.entries.size(); ++mi) {
                    if (mi > 0u) {
                        std::cout << ',';
                    }
                    const auto& me = matrix_res.entries[mi];
                    std::cout
                        << "{\"weather_tod\":\"" << me.weather_tod << "\""
                        << ",\"weather_mood\":\"" << captain::to_string(me.weather_mood) << "\""
                        << ",\"frame_hash\":" << me.frame_hash_fnv1a
                        << ",\"lut_digest\":\"" << hex_u64(me.lut_digest_fnv1a) << "\"}";
                }
                std::cout << "]}\n";
                return 0;
            }
        }

        bool has_exported_resolve_bundle = false;
        captain::Hd2dToyboxResolveBundleResult resolve_bundle_res{};
        if (!export_resolve_bundle_dir.empty()) {
            if (!renderer->export_resolve_reference_bundle(
                    export_resolve_bundle_dir,
                    std::max(1u, frame_num),
                    &resolve_bundle_res,
                    &err,
                    repo_root_override)) {
                std::cerr << "Error exporting Resolve reference bundle: " << err << '\n';
                return 1;
            }
            has_exported_resolve_bundle = true;
            if (render_bmp_path.empty() && !pick_focus) {
                std::cout
                    << "{\"ok\":true,\"action\":\"export_resolve_bundle\""
                    << ",\"output_dir\":" << json_escape_str(resolve_bundle_res.output_dir)
                    << ",\"manifest_path\":" << json_escape_str(resolve_bundle_res.manifest_path)
                    << ",\"width\":" << resolve_bundle_res.width
                    << ",\"height\":" << resolve_bundle_res.height
                    << ",\"frame_num\":" << resolve_bundle_res.frame_num
                    << ",\"lut_size\":" << resolve_bundle_res.lut_size
                    << ",\"lut_digest\":\"" << hex_u64(resolve_bundle_res.lut_digest_fnv1a) << "\""
                    << ",\"classic_frame_hash\":" << resolve_bundle_res.classic_frame_hash_fnv1a
                    << ",\"hd2d_frame_hash\":" << resolve_bundle_res.hd2d_frame_hash_fnv1a
                    << ",\"depth_frame_hash\":" << resolve_bundle_res.depth_frame_hash_fnv1a
                    << ",\"showcase_scene\":\"" << captain::to_string(resolve_bundle_res.showcase_scene) << "\""
                    << ",\"weather_mood\":\"" << captain::to_string(resolve_bundle_res.weather_mood) << "\""
                    << ",\"weather_tod\":\"" << captain::to_weather_tod_string(resolve_bundle_res.weather_mood) << "\""
                    << ",\"active_backend\":\"" << captain::to_string(resolve_bundle_res.active_backend) << "\""
                    << ",\"files\":{\"classic_ref\":" << json_escape_str(resolve_bundle_res.classic_ref_path)
                    << ",\"hd2d_ref\":" << json_escape_str(resolve_bundle_res.hd2d_ref_path)
                    << ",\"depth_ref\":" << json_escape_str(resolve_bundle_res.depth_ref_path)
                    << ",\"cube\":" << json_escape_str(resolve_bundle_res.cube_path)
                    << ",\"cdl\":" << json_escape_str(resolve_bundle_res.cdl_path)
                    << ",\"camera_sweep\":" << json_escape_str(resolve_bundle_res.camera_sweep_path)
                    << ",\"import_guide\":" << json_escape_str(resolve_bundle_res.import_guide_path)
                    << ",\"manifest\":" << json_escape_str(resolve_bundle_res.manifest_path)
                    << "}}\n";
                return 0;
            }
        }

        renderer->step_frame(frame_num);
        if (!renderer->render_sandbox_frame()) {
            std::cerr << "Toybox frame render failed\n";
            return 1;
        }

        if (!render_bmp_path.empty()) {
            if (!captain::write_hd2d_toybox_bmp_file(
                    render_bmp_path,
                    renderer->width(),
                    renderer->height(),
                    renderer->rgba_data(),
                    &err)) {
                std::cerr << "BMP write failed: " << err << '\n';
                return 1;
            }
        }

        const auto st = renderer->last_stats();
        if (pick_focus) {
            const float picked_depth = renderer->sample_scene_depth_at_uv(pick_u, pick_v);
            char uv_buf[192]{};
            std::snprintf(
                uv_buf,
                sizeof(uv_buf),
                "{\"ok\":true,\"u\":%.6f,\"v\":%.6f,\"depth\":%.6f,\"focal_distance\":%.6f",
                static_cast<double>(pick_u),
                static_cast<double>(pick_v),
                static_cast<double>(picked_depth),
                static_cast<double>(picked_depth));
            std::cout
                << uv_buf
                << ",\"width\":" << st.width
                << ",\"height\":" << st.height
                << ",\"compare_mode\":\"" << captain::to_string(compare_mode) << "\""
                << ",\"showcase_scene\":\"" << captain::to_string(st.showcase_scene) << "\""
                << ",\"camera_view\":\"" << captain::to_string(st.camera_view) << "\""
                << ",\"stage\":" << static_cast<unsigned>(st.stage)
                << ",\"texture_source\":\"" << captain::to_string(st.texture_source) << "\""
                << ",\"chr_tile_count\":" << st.chr_tile_count
                << ",\"pack_sprite_count\":" << st.pack_sprite_count
                << ",\"live_snapshot_active\":" << (st.live_snapshot_active ? "true" : "false")
                << ",\"requested_backend\":\"" << captain::to_string(renderer->requested_backend()) << "\""
                << ",\"active_backend\":\"" << captain::to_string(st.active_backend) << "\""
                << ",\"frame_hash\":" << st.frame_hash_fnv1a << "}\n";
            return 0;
        }
        std::cout
            << "{\"ok\":true,\"width\":" << st.width
            << ",\"height\":" << st.height
            << ",\"active_particles\":" << st.active_particles
            << ",\"lut_applied\":" << (st.lut_applied ? "true" : "false")
            << ",\"lut_size\":" << st.lut_size
            << ",\"lut_synthesized\":" << (st.lut_synthesized ? "true" : "false")
            << ",\"shadows_drawn\":" << (st.shadows_drawn ? "true" : "false")
            << ",\"dof_applied\":" << (st.dof_applied ? "true" : "false")
            << ",\"custom_sprite_active\":" << (st.custom_sprite_active ? "true" : "false")
            << ",\"custom_shader_active\":" << (st.custom_shader_active ? "true" : "false")
            << ",\"stage\":" << static_cast<unsigned>(st.stage)
            << ",\"texture_source\":\"" << captain::to_string(st.texture_source) << "\""
            << ",\"chr_tile_count\":" << st.chr_tile_count
            << ",\"pack_sprite_count\":" << st.pack_sprite_count
            << ",\"live_snapshot_active\":" << (st.live_snapshot_active ? "true" : "false")
            << ",\"requested_backend\":\"" << captain::to_string(renderer->requested_backend()) << "\""
            << ",\"active_backend\":\"" << captain::to_string(st.active_backend) << "\""
            << ",\"showcase_scene\":\"" << captain::to_string(st.showcase_scene) << "\""
            << ",\"camera_view\":\"" << captain::to_string(st.camera_view) << "\""
            << ",\"weather_mood\":\"" << captain::to_string(st.weather_mood) << "\""
            << ",\"weather_tod\":\"" << captain::to_weather_tod_string(st.weather_mood) << "\""
            << ",\"frame_hash\":" << st.frame_hash_fnv1a;
        if (st.lut_synthesized) {
            std::cout << ",\"synth_preset\":\"" << captain::to_string(synth_params.preset) << "\"";
        }
        if (!export_cube_path.empty()) {
            std::cout << ",\"exported_cube\":" << json_escape_str(export_cube_path);
        }
        if (has_exported_pack) {
            std::cout << ",\"exported_look_pack\":" << json_escape_str(exported_pack.pack_dir);
        }
        if (has_exported_resolve_bundle) {
            std::cout << ",\"exported_resolve_bundle\":" << json_escape_str(resolve_bundle_res.output_dir);
        }
        if (has_imported_pack) {
            std::cout
                << ",\"imported_look_pack\":" << json_escape_str(imported_pack.pack_dir)
                << ",\"look\":" << captain::serialize_hd2d_toybox_look_json(imported_pack.look);
        }
        std::cout << "}\n";
        return 0;
    } catch (const std::exception& exc) {
        std::cerr << "Fatal error: " << exc.what() << '\n';
        return 1;
    }
}
