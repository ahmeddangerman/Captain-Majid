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

void print_usage() {
    std::cout
        << "captain-hd2d-toybox [--self-check | --print-default-json |\n"
        << "  --render-bmp OUT.bmp [--look A.json] [--look-b B.json] [--lut FILE.cube]\n"
        << "  [--custom-glsl FILE.frag] [--compare slot_a|slot_b|classic_original|split_wipe|depth_map|side_by_side]\n"
        << "  [--split-ratio 0.5] [--backend auto|cpu|gl33] [--trigger-burst dust|spark|rain]\n"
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
        bool force_pixel_grid = false;
        bool pick_focus = false;
        float pick_u = 0.5f;
        float pick_v = 0.5f;
        std::string render_bmp_path;
        std::string look_a_path;
        std::string look_b_path;
        std::string lut_override_path;
        std::string custom_glsl_override_path;
        captain::Hd2dToyboxCompareMode compare_mode = captain::Hd2dToyboxCompareMode::slot_a;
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
            } else if (opt == "--custom-glsl" && i < argc) {
                custom_glsl_override_path = argv[i++];
            } else if (opt == "--compare" && i < argc) {
                if (!captain::parse_hd2d_toybox_compare_mode(argv[i++], compare_mode)) {
                    std::cerr << "Invalid --compare value\n";
                    return 2;
                }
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

        auto renderer = std::make_unique<captain::Hd2dToyboxRenderer>();
        std::string err;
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
        renderer->set_look_a(look_a);
        renderer->set_look_b(look_b);
        renderer->set_compare_mode(compare_mode);
        renderer->set_split_ratio(split_ratio);

        const std::string& lut_path_a = !lut_override_path.empty() ? lut_override_path : look_a.lut_cube_path;
        if (!lut_path_a.empty()) {
            captain::Hd2dCubeLut3D lut;
            if (!captain::load_hd2d_cube_lut_file(lut_path_a, lut, &err)) {
                std::cerr << "Error loading LUT: " << err << '\n';
                return 1;
            }
            renderer->set_lut_a(&lut);
        }
        if (!look_b.lut_cube_path.empty()) {
            captain::Hd2dCubeLut3D lut_b;
            if (!captain::load_hd2d_cube_lut_file(look_b.lut_cube_path, lut_b, &err)) {
                std::cerr << "Error loading LUT B: " << err << '\n';
                return 1;
            }
            renderer->set_lut_b(&lut_b);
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
            << ",\"shadows_drawn\":" << (st.shadows_drawn ? "true" : "false")
            << ",\"dof_applied\":" << (st.dof_applied ? "true" : "false")
            << ",\"custom_sprite_active\":" << (st.custom_sprite_active ? "true" : "false")
            << ",\"custom_shader_active\":" << (st.custom_shader_active ? "true" : "false")
            << ",\"requested_backend\":\"" << captain::to_string(renderer->requested_backend()) << "\""
            << ",\"active_backend\":\"" << captain::to_string(st.active_backend) << "\""
            << ",\"frame_hash\":" << st.frame_hash_fnv1a << "}\n";
        return 0;
    } catch (const std::exception& exc) {
        std::cerr << "Fatal error: " << exc.what() << '\n';
        return 1;
    }
}
