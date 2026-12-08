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
#include <iostream>
#include <memory>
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
        << "  [--sprite-rgba SLOT W H RAW_BIN]]\n";
}

} // namespace

int main(int argc, char** argv) {
    try {
        if (argc <= 1) {
            print_usage();
            return 0;
        }
        bool self_check = false;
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
