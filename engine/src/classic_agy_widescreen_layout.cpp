#include "captain/classic_agy_widescreen_layout.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace captain::agy {
namespace {

constexpr int max_dimension = 32768;
constexpr std::int64_t max_numerator = std::int64_t{1} << 40;
constexpr std::int64_t max_denominator = std::int64_t{1} << 20;

bool fail(std::string* error, const char* message) {
    if (error != nullptr) *error = message;
    return false;
}

void clear_error(std::string* error) {
    if (error != nullptr) error->clear();
}

void require(bool condition, const char* message) {
    if (!condition) throw std::invalid_argument(message);
}

bool in_range(int value, int low, int high) noexcept {
    return value >= low && value <= high;
}

int fraction(int extent, int permille) noexcept {
    return extent * permille / 1000;
}

WidescreenRect fit(WidescreenRect bounds, int aspect_w, int aspect_h) noexcept {
    const int unit = std::min(bounds.width / aspect_w, bounds.height / aspect_h);
    const int width = unit * aspect_w;
    const int height = unit * aspect_h;
    return {bounds.x + (bounds.width - width) / 2,
            bounds.y + (bounds.height - height) / 2, width, height};
}

WidescreenRect inset(WidescreenRect rect, int horizontal, int vertical) noexcept {
    return {rect.x + horizontal, rect.y + vertical,
            rect.width - 2 * horizontal, rect.height - 2 * vertical};
}

WidescreenRect mirror(WidescreenRect rect, WidescreenRect canvas) noexcept {
    return {2 * canvas.x + canvas.width - rect.x - rect.width,
            rect.y, rect.width, rect.height};
}

bool valid_viewport(WidescreenRect rect) noexcept {
    return in_range(rect.x, 0, max_dimension) && in_range(rect.y, 0, max_dimension)
        && in_range(rect.width, 2, max_dimension - rect.x)
        && in_range(rect.height, 2, max_dimension - rect.y);
}

void validate_pitch_point(WidescreenPitchPoint point) {
    require(in_range(point.x, 48, 207) && in_range(point.y, 80, 175),
            "Logical pitch point outside X=48..207, Y=80..175");
}

WidescreenRational rational(std::int64_t numerator, std::int64_t denominator) noexcept {
    const auto divisor = std::gcd(numerator, denominator);
    return {numerator / divisor, denominator / divisor};
}

WidescreenRational add(WidescreenRational a, WidescreenRational b) noexcept {
    return rational(a.numerator * b.denominator + b.numerator * a.denominator,
                    a.denominator * b.denominator);
}

void validate_fraction(WidescreenRational value) {
    require(value.numerator >= -max_numerator && value.numerator <= max_numerator
        && value.denominator >= 1 && value.denominator <= max_denominator,
        "Screen fraction exceeds supported exact arithmetic bounds");
}

WidescreenRational camera_scale(WidescreenRect viewport) noexcept {
    const int width = viewport.width - 1;
    const int height = viewport.height - 1;
    if (width * 95 <= height * 159) return rational(width, 159);
    return rational(height, 95);
}

void validate_camera(const WidescreenCamera& camera) {
    require(valid_viewport(camera.viewport), "Invalid camera viewport");
    const auto expected = camera_scale(camera.viewport);
    const auto scale = camera.pixels_per_pitch_unit;
    // Require canonical derived scale so forged camera state cannot overflow.
    require(scale.numerator == expected.numerator && scale.denominator == expected.denominator,
            "Camera scale must be the canonical full-pitch uniform scale");
}

WidescreenRational project_axis(int origin, int extent, int coordinate,
                              WidescreenRational scale) noexcept {
    return add({2LL * origin + extent - 1, 2},
               rational((2LL * coordinate - 255) * scale.numerator, 2 * scale.denominator));
}

WidescreenScreenPoint project_unchecked(const WidescreenCamera& camera,
                                       WidescreenPitchPoint point) noexcept {
    return {project_axis(camera.viewport.x, camera.viewport.width, point.x,
                         camera.pixels_per_pitch_unit),
            project_axis(camera.viewport.y, camera.viewport.height, point.y,
                         camera.pixels_per_pitch_unit)};
}

WidescreenRational unproject_axis(int origin, int extent, WidescreenRational coordinate,
                                WidescreenRational scale) noexcept {
    auto offset = add(coordinate, {-(2LL * origin + extent - 1), 2});
    offset = rational(offset.numerator * scale.denominator,
                      offset.denominator * scale.numerator);
    return add(offset, {255, 2});
}

WidescreenScreenPoint unproject_unchecked(const WidescreenCamera& camera,
                                         const WidescreenScreenPoint& point) noexcept {
    return {unproject_axis(camera.viewport.x, camera.viewport.width, point.x,
                           camera.pixels_per_pitch_unit),
            unproject_axis(camera.viewport.y, camera.viewport.height, point.y,
                           camera.pixels_per_pitch_unit)};
}

bool bounded(WidescreenRational value, int low, int high) noexcept {
    return value.numerator >= low * value.denominator
        && value.numerator <= high * value.denominator;
}

std::int64_t rounded(WidescreenRational value) noexcept {
    auto quotient = value.numerator / value.denominator;
    auto remainder = value.numerator % value.denominator;
    if (remainder < 0) {
        --quotient;
        remainder += value.denominator;
    }
    return quotient + (remainder * 2 >= value.denominator ? 1 : 0);
}

std::uint32_t distance_squared(WidescreenPitchPoint a, WidescreenPitchPoint b) noexcept {
    const int dx = a.x - b.x;
    const int dy = a.y - b.y;
    return static_cast<std::uint32_t>(dx * dx + dy * dy);
}

constexpr std::array<std::string_view, 12> keys{{
    "format_version", "mode", "cinema_mode", "margin_permille", "gap_permille",
    "scoreboard_permille", "action_dock_permille", "radar_permille",
    "safe_action_permille", "safe_title_permille", "dialogue_permille", "portrait_permille"
}};

std::string_view mode_name(WidescreenLayoutMode mode) noexcept {
    switch (mode) {
    case WidescreenLayoutMode::Classic4x3: return "Classic4x3";
    case WidescreenLayoutMode::Widescreen16x9ExpandedPitch: return "Widescreen16x9ExpandedPitch";
    case WidescreenLayoutMode::Widescreen16x9SideHud: return "Widescreen16x9SideHud";
    }
    return {};
}

std::string_view cinema_name(CinemaFramingMode mode) noexcept {
    switch (mode) {
    case CinemaFramingMode::Framed4x3WithSideArt: return "Framed4x3WithSideArt";
    case CinemaFramingMode::Panoramic16x9SafeZone: return "Panoramic16x9SafeZone";
    }
    return {};
}

// Deliberately schema-specific: no recursion, number coercion, locale dependence,
// arbitrary string storage, or external JSON/UTF-8 symbols.
class ConfigParser {
public:
    explicit ConfigParser(std::string_view input) : input_(input) {}

    WidescreenLayoutConfig parse() {
        require(!input_.empty() && input_.size() <= 4096, "JSON length must be 1..4096 bytes");
        WidescreenLayoutConfig result;
        unsigned int seen = 0;
        expect('{');
        for (std::size_t field = 0; field < keys.size(); ++field) {
            if (field != 0) expect(',');
            const auto key = string();
            const auto found = std::find(keys.begin(), keys.end(), key);
            require(found != keys.end(), "Unknown layout-config field");
            const auto index = static_cast<unsigned int>(found - keys.begin());
            const unsigned int bit = 1U << index;
            require((seen & bit) == 0, "Duplicate layout-config field");
            seen |= bit;
            expect(':');
            if (index == 1) {
                const auto name = string();
                if (name == "Classic4x3") result.mode = WidescreenLayoutMode::Classic4x3;
                else if (name == "Widescreen16x9ExpandedPitch")
                    result.mode = WidescreenLayoutMode::Widescreen16x9ExpandedPitch;
                else if (name == "Widescreen16x9SideHud")
                    result.mode = WidescreenLayoutMode::Widescreen16x9SideHud;
                else throw std::invalid_argument("Unknown layout mode");
            } else if (index == 2) {
                const auto name = string();
                if (name == "Framed4x3WithSideArt")
                    result.cinema_mode = CinemaFramingMode::Framed4x3WithSideArt;
                else if (name == "Panoramic16x9SafeZone")
                    result.cinema_mode = CinemaFramingMode::Panoramic16x9SafeZone;
                else throw std::invalid_argument("Unknown cinema mode");
            } else {
                const int value = integer();
                switch (index) {
                case 0: result.format_version = static_cast<std::uint32_t>(value); break;
                case 3: result.margin_permille = value; break;
                case 4: result.gap_permille = value; break;
                case 5: result.scoreboard_permille = value; break;
                case 6: result.action_dock_permille = value; break;
                case 7: result.radar_permille = value; break;
                case 8: result.safe_action_permille = value; break;
                case 9: result.safe_title_permille = value; break;
                case 10: result.dialogue_permille = value; break;
                case 11: result.portrait_permille = value; break;
                default: throw std::invalid_argument("Invalid layout-config field");
                }
            }
        }
        expect('}');
        whitespace();
        require(position_ == input_.size(), "Trailing layout-config JSON data");
        std::string error;
        require(validate_widescreen_layout_config(result, &error), "Layout-config values out of bounds");
        return result;
    }

private:
    void whitespace() noexcept {
        while (position_ < input_.size()) {
            const char ch = input_[position_];
            if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r') break;
            ++position_;
        }
    }

    void expect(char ch) {
        whitespace();
        require(position_ < input_.size() && input_[position_] == ch,
                "Missing or unexpected layout-config JSON token");
        ++position_;
    }

    unsigned int hex4() {
        unsigned int value = 0;
        for (int digit = 0; digit < 4; ++digit) {
            require(position_ < input_.size(), "Truncated Unicode escape");
            const char ch = input_[position_++];
            value *= 16;
            if (ch >= '0' && ch <= '9') value += static_cast<unsigned int>(ch - '0');
            else if (ch >= 'a' && ch <= 'f') value += static_cast<unsigned int>(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') value += static_cast<unsigned int>(ch - 'A' + 10);
            else throw std::invalid_argument("Invalid Unicode escape");
        }
        return value;
    }

    std::string string() {
        expect('"');
        std::string result;
        while (position_ < input_.size()) {
            char ch = input_[position_++];
            if (ch == '"') return result;
            require(static_cast<unsigned char>(ch) >= 0x20U
                && static_cast<unsigned char>(ch) <= 0x7FU, "Schema strings must be ASCII");
            if (ch == '\\') {
                require(position_ < input_.size(), "Truncated string escape");
                ch = input_[position_++];
                switch (ch) {
                case '"': case '\\': case '/': break;
                case 'b': ch = '\b'; break;
                case 'f': ch = '\f'; break;
                case 'n': ch = '\n'; break;
                case 'r': ch = '\r'; break;
                case 't': ch = '\t'; break;
                case 'u': {
                    const auto value = hex4();
                    require(value <= 0x7FU, "Schema strings must decode to ASCII");
                    ch = static_cast<char>(value);
                    break;
                }
                default: throw std::invalid_argument("Invalid string escape");
                }
            }
            require(result.size() < 64, "Layout-config schema string too long");
            result.push_back(ch);
        }
        throw std::invalid_argument("Unterminated string");
    }

    int integer() {
        whitespace();
        require(position_ < input_.size() && input_[position_] >= '0'
            && input_[position_] <= '9', "Expected unsigned decimal integer");
        const bool leading_zero = input_[position_] == '0';
        int value = input_[position_++] - '0';
        while (position_ < input_.size() && input_[position_] >= '0' && input_[position_] <= '9') {
            require(!leading_zero, "Leading zero in JSON number");
            const int digit = input_[position_++] - '0';
            require(value <= ((std::numeric_limits<int>::max)() - digit) / 10,
                    "JSON integer overflow");
            value = value * 10 + digit;
        }
        return value;
    }

    std::string_view input_;
    std::size_t position_ = 0;
};

} // namespace

bool validate_widescreen_layout_config(const WidescreenLayoutConfig& config, std::string* error_out) {
    if (config.format_version != 1) return fail(error_out, "Unsupported layout-config version");
    if (mode_name(config.mode).empty()) return fail(error_out, "Invalid layout mode");
    if (cinema_name(config.cinema_mode).empty()) return fail(error_out, "Invalid cinema framing mode");
    if (!in_range(config.margin_permille, 0, 80) || !in_range(config.gap_permille, 0, 40)
        || !in_range(config.scoreboard_permille, 60, 200)
        || !in_range(config.action_dock_permille, 100, 300)
        || !in_range(config.radar_permille, 150, 400)
        || !in_range(config.safe_action_permille, 0, 150)
        || !in_range(config.safe_title_permille, config.safe_action_permille, 200)
        || !in_range(config.dialogue_permille, 150, 400)
        || !in_range(config.portrait_permille, 150, 400)) {
        return fail(error_out, "Layout-config fraction outside supported bounds");
    }
    clear_error(error_out);
    return true;
}

WidescreenLayout compute_widescreen_layout(
    int window_w, int window_h, const WidescreenLayoutConfig& config, bool is_rtl) {
    std::string error;
    if (!validate_widescreen_layout_config(config, &error)) throw std::invalid_argument(error);
    require(in_range(window_w, 1, max_dimension) && in_range(window_h, 1, max_dimension),
            "Window dimensions must be 1..32768");
    const bool classic = config.mode == WidescreenLayoutMode::Classic4x3;
    WidescreenLayout result;
    result.window_width = window_w;
    result.window_height = window_h;
    result.mode = config.mode;
    result.is_rtl = is_rtl;
    result.content = fit({0, 0, window_w, window_h}, classic ? 4 : 16, classic ? 3 : 9);
    require(result.content.width >= (classic ? 16 : 64), "Window too small for selected layout mode");
    const int shorter = std::min(result.content.width, result.content.height);
    const int margin = fraction(shorter, config.margin_permille);
    const int gap = fraction(shorter, config.gap_permille);
    const auto inner = inset(result.content, margin, margin);
    const int score_height = std::max(1, fraction(inner.height, config.scoreboard_permille));
    const int dock_height = std::max(1, fraction(inner.height, config.action_dock_permille));
    if (config.mode == WidescreenLayoutMode::Widescreen16x9SideHud) {
        const auto pitch = fit(inner, 4, 3);
        result.pitch_viewport = {inner.x, pitch.y, pitch.width, pitch.height};
        const int panel_x = inner.x + pitch.width + gap;
        const int panel_width = inner.width - pitch.width - gap;
        result.scoreboard_hud = {panel_x, inner.y, panel_width, score_height};
        result.action_menu_dock = {panel_x, inner.y + inner.height - dock_height, panel_width, dock_height};
        result.radar_panel = {panel_x, inner.y + score_height + gap, panel_width,
                             inner.height - score_height - dock_height - 2 * gap};
    } else {
        result.scoreboard_hud = {inner.x, inner.y, inner.width, score_height};
        result.pitch_viewport = {inner.x, inner.y + score_height + gap, inner.width,
                                 inner.height - score_height - dock_height - 2 * gap};
        const int radar_width = std::max(1, fraction(inner.width, config.radar_permille));
        const int dock_y = inner.y + inner.height - dock_height;
        result.radar_panel = {inner.x, dock_y, radar_width, dock_height};
        result.action_menu_dock = {inner.x + radar_width + gap, dock_y,
                                   inner.width - radar_width - gap, dock_height};
    }

    auto& cinema = result.cinema;
    const bool framed = config.cinema_mode == CinemaFramingMode::Framed4x3WithSideArt;
    cinema.viewport = fit(result.content, framed ? 4 : 16, framed ? 3 : 9);
    if (framed && cinema.viewport.x > result.content.x) {
        const int left_width = cinema.viewport.x - result.content.x;
        const int right_x = cinema.viewport.x + cinema.viewport.width;
        cinema.side_art_left = {result.content.x, result.content.y, left_width, result.content.height};
        cinema.side_art_right = {right_x, result.content.y,
            result.content.x + result.content.width - right_x, result.content.height};
    }
    cinema.safe_action = inset(cinema.viewport,
        fraction(cinema.viewport.width, config.safe_action_permille),
        fraction(cinema.viewport.height, config.safe_action_permille));
    cinema.safe_title = inset(cinema.viewport,
        fraction(cinema.viewport.width, config.safe_title_permille),
        fraction(cinema.viewport.height, config.safe_title_permille));
    const auto title = cinema.safe_title;
    const int band_height = std::max(1, fraction(title.height, config.dialogue_permille));
    const int portrait_width = std::max(1, fraction(title.width, config.portrait_permille));
    const int cinema_gap = std::min(gap, title.width / 8);
    const int band_y = title.y + title.height - band_height;
    cinema.portrait = {title.x, band_y, portrait_width, band_height};
    cinema.dialogue = {title.x + portrait_width + cinema_gap, band_y,
                       title.width - portrait_width - cinema_gap, band_height};
    if (is_rtl) {
        result.pitch_viewport = mirror(result.pitch_viewport, result.content);
        result.scoreboard_hud = mirror(result.scoreboard_hud, result.content);
        result.radar_panel = mirror(result.radar_panel, result.content);
        result.action_menu_dock = mirror(result.action_menu_dock, result.content);
        cinema.portrait = mirror(cinema.portrait, result.content);
        cinema.dialogue = mirror(cinema.dialogue, result.content);
    }
    return result;
}

WidescreenCamera compute_widescreen_camera(const WidescreenLayout& layout) {
    require(in_range(layout.window_width, 1, max_dimension)
        && in_range(layout.window_height, 1, max_dimension)
        && valid_viewport(layout.pitch_viewport), "Invalid layout for camera");
    const auto rect = layout.pitch_viewport;
    require(rect.x + rect.width <= layout.window_width && rect.y + rect.height <= layout.window_height,
            "Camera viewport outside layout window");
    return {rect, camera_scale(rect)};
}

WidescreenScreenPoint project_pitch_to_screen(const WidescreenCamera& camera, WidescreenPitchPoint point) {
    validate_camera(camera);
    validate_pitch_point(point);
    return project_unchecked(camera, point);
}

bool unproject_screen_to_pitch(
    const WidescreenCamera& camera, const WidescreenScreenPoint& screen,
    WidescreenPitchPoint& out_point, std::string* error_out) {
    try {
        validate_camera(camera);
        validate_fraction(screen.x);
        validate_fraction(screen.y);
        const auto point = unproject_unchecked(camera, screen);
        require(point.x.denominator == 1 && point.y.denominator == 1
            && bounded(point.x, 48, 207) && bounded(point.y, 80, 175),
            "Screen coordinate is off the logical pitch grid");
        out_point = {static_cast<int>(point.x.numerator), static_cast<int>(point.y.numerator)};
        clear_error(error_out);
        return true;
    } catch (const std::invalid_argument& error) {
        return fail(error_out, error.what());
    }
}

WidescreenPixelPoint round_screen_to_pixel(const WidescreenScreenPoint& screen) {
    validate_fraction(screen.x);
    validate_fraction(screen.y);
    const auto x = rounded(screen.x);
    const auto y = rounded(screen.y);
    require(x >= (std::numeric_limits<int>::min)() && x <= (std::numeric_limits<int>::max)()
        && y >= (std::numeric_limits<int>::min)() && y <= (std::numeric_limits<int>::max)(),
        "Rounded screen coordinate exceeds integer range");
    return {static_cast<int>(x), static_cast<int>(y)};
}

bool pick_pitch_from_pixel(
    const WidescreenCamera& camera, WidescreenPixelPoint pixel,
    WidescreenPitchPoint& out_point, std::string* error_out) {
    try {
        validate_camera(camera);
        const auto viewport = camera.viewport;
        require(pixel.x >= viewport.x && pixel.x < viewport.x + viewport.width
            && pixel.y >= viewport.y && pixel.y < viewport.y + viewport.height,
            "Pixel outside camera viewport");
        const auto point = unproject_unchecked(camera, {{pixel.x, 1}, {pixel.y, 1}});
        require(bounded(point.x, 48, 207) && bounded(point.y, 80, 175),
                "Pixel outside projected pitch extent");
        out_point = {static_cast<int>(rounded(point.x)), static_cast<int>(rounded(point.y))};
        clear_error(error_out);
        return true;
    } catch (const std::invalid_argument& error) {
        return fail(error_out, error.what());
    }
}

std::uint32_t logical_pitch_distance_squared(WidescreenPitchPoint from, WidescreenPitchPoint to) {
    validate_pitch_point(from);
    validate_pitch_point(to);
    return distance_squared(from, to);
}

bool logical_defender_reaches(
    WidescreenPitchPoint defender, WidescreenPitchPoint target, std::uint32_t reach_squared) {
    return logical_pitch_distance_squared(defender, target) <= reach_squared;
}

bool verify_aspect_invariance(
    const WidescreenLayout& classic_layout, const WidescreenLayout& wide_layout,
    AspectInvarianceReport* out_report, std::string* error_out) {
    try {
        require(classic_layout.mode == WidescreenLayoutMode::Classic4x3
            && (wide_layout.mode == WidescreenLayoutMode::Widescreen16x9ExpandedPitch
                || wide_layout.mode == WidescreenLayoutMode::Widescreen16x9SideHud),
            "Aspect proof requires Classic4x3 and a widescreen layout");
        const auto classic = compute_widescreen_camera(classic_layout);
        const auto wide = compute_widescreen_camera(wide_layout);
        constexpr std::array<WidescreenPitchPoint, 5> anchors{{
            {48, 80}, {207, 80}, {48, 175}, {207, 175}, {128, 128}
        }};
        constexpr std::array<std::uint32_t, 6> reaches{{0, 1, 25, 256, 1024, 34306}};
        AspectInvarianceReport report;
        for (int y = 80; y <= 175; ++y) {
            for (int x = 48; x <= 207; ++x) {
                const WidescreenPitchPoint original{x, y};
                const auto a = unproject_unchecked(classic, project_unchecked(classic, original));
                const auto b = unproject_unchecked(wide, project_unchecked(wide, original));
                require(a.x.denominator == 1 && a.y.denominator == 1
                    && b.x.denominator == 1 && b.y.denominator == 1
                    && a.x.numerator == x && b.x.numerator == x
                    && a.y.numerator == y && b.y.numerator == y,
                    "Logical pitch coordinate changed across aspects");
                const WidescreenPitchPoint recovered_a{static_cast<int>(a.x.numerator), static_cast<int>(a.y.numerator)};
                const WidescreenPitchPoint recovered_b{static_cast<int>(b.x.numerator), static_cast<int>(b.y.numerator)};
                ++report.pitch_points_checked;
                for (const auto anchor : anchors) {
                    const auto expected = distance_squared(original, anchor);
                    const auto distance_a = distance_squared(recovered_a, anchor);
                    const auto distance_b = distance_squared(recovered_b, anchor);
                    require(distance_a == expected && distance_b == expected,
                            "Logical pass distance changed across aspects");
                    ++report.pass_distance_checks;
                    for (const auto reach : reaches) {
                        require((distance_a <= reach) == (expected <= reach)
                            && (distance_b <= reach) == (expected <= reach),
                            "Logical defender reach changed across aspects");
                        ++report.defender_reach_checks;
                    }
                }
            }
        }
        if (out_report != nullptr) *out_report = report;
        clear_error(error_out);
        return true;
    } catch (const std::invalid_argument& error) {
        return fail(error_out, error.what());
    }
}

bool serialize_widescreen_layout_config_json(
    const WidescreenLayoutConfig& config, std::string& out_json, std::string* error_out) {
    auto* diagnostic = error_out == &out_json ? nullptr : error_out;
    if (!validate_widescreen_layout_config(config, diagnostic)) return false;
    std::string result = "{\"format_version\":1,\"mode\":\"";
    result += mode_name(config.mode);
    result += "\",\"cinema_mode\":\"";
    result += cinema_name(config.cinema_mode);
    result += '"';
    const std::array<int, 9> values{{config.margin_permille, config.gap_permille,
        config.scoreboard_permille, config.action_dock_permille, config.radar_permille,
        config.safe_action_permille, config.safe_title_permille, config.dialogue_permille,
        config.portrait_permille}};
    for (std::size_t index = 0; index < values.size(); ++index) {
        result += ",\"";
        result += keys[index + 3];
        result += "\":";
        result += std::to_string(values[index]);
    }
    result += '}';
    out_json = std::move(result);
    clear_error(diagnostic);
    return true;
}

bool parse_widescreen_layout_config_json(
    std::string_view json, WidescreenLayoutConfig& out_config, std::string* error_out) {
    try {
        const auto parsed = ConfigParser(json).parse();
        out_config = parsed;
        clear_error(error_out);
        return true;
    } catch (const std::invalid_argument& error) {
        return fail(error_out, error.what());
    }
}

} // namespace captain::agy
