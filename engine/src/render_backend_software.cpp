#include "captain/render_backend.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace captain {
namespace {

std::uint8_t clamp_u8(float v) noexcept {
    if (v <= 0.0f) {
        return 0u;
    }
    if (v >= 255.0f) {
        return 255u;
    }
    return static_cast<std::uint8_t>(v + 0.5f);
}

ClassicRgbaColor unpack_rrggbbaa(std::uint32_t rgba, float alpha_scale) noexcept {
    ClassicRgbaColor c = ClassicRgbaColor::from_rgba_u32(rgba);
    const float a = static_cast<float>(c.a) * std::max(0.0f, std::min(1.0f, alpha_scale));
    c.a = clamp_u8(a);
    return c;
}

ClassicRgbaColor lerp_rgba(std::uint32_t c0, std::uint32_t c1, float t) noexcept {
    const ClassicRgbaColor a = ClassicRgbaColor::from_rgba_u32(c0);
    const ClassicRgbaColor b = ClassicRgbaColor::from_rgba_u32(c1);
    const float u = std::max(0.0f, std::min(1.0f, t));
    return ClassicRgbaColor{
        clamp_u8(static_cast<float>(a.r) + (static_cast<float>(b.r) - static_cast<float>(a.r)) * u),
        clamp_u8(static_cast<float>(a.g) + (static_cast<float>(b.g) - static_cast<float>(a.g)) * u),
        clamp_u8(static_cast<float>(a.b) + (static_cast<float>(b.b) - static_cast<float>(a.b)) * u),
        clamp_u8(static_cast<float>(a.a) + (static_cast<float>(b.a) - static_cast<float>(a.a)) * u)
    };
}

bool preset_requires_postprocess(const ClassicShaderPreset& preset) noexcept {
    return preset.scanline_strength > 0.0f ||
           preset.mask_strength > 0.0f ||
           preset.curvature > 0.0f ||
           preset.bloom_strength > 0.0f ||
           std::abs(preset.gamma - 2.2f) > 0.001f ||
           std::abs(preset.saturation - 1.0f) > 0.001f ||
           std::abs(preset.warmth) > 0.001f ||
           preset.vignette_strength > 0.0f;
}

void draw_shockwave_ring_on_surface(
    ClassicRgbaSurface& surface,
    const RenderShockwaveRingPayload& ring,
    float cam_x,
    float cam_y) {
    if (ring.color.a == 0u || ring.radius <= 0.5f) {
        return;
    }
    const float cx = ring.x + cam_x;
    const float cy = ring.y + cam_y;
    const float half_thick = std::max(0.75f, ring.thickness_px * 0.5f);
    const float outer_r = ring.radius + half_thick;
    const float inner_r = std::max(0.0f, ring.radius - half_thick);
    const int min_x = std::max(0, static_cast<int>(std::floor(cx - outer_r - 1.0f)));
    const int max_x = std::min(surface.width - 1, static_cast<int>(std::ceil(cx + outer_r + 1.0f)));
    const int min_y = std::max(0, static_cast<int>(std::floor(cy - outer_r - 1.0f)));
    const int max_y = std::min(surface.height - 1, static_cast<int>(std::ceil(cy + outer_r + 1.0f)));

    for (int y = min_y; y <= max_y; ++y) {
        const float dy = static_cast<float>(y) - cy;
        for (int x = min_x; x <= max_x; ++x) {
            const float dx = static_cast<float>(x) - cx;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < inner_r || dist > outer_r) {
                continue;
            }
            const float edge_dist = std::abs(dist - ring.radius);
            const float falloff = std::max(0.0f, 1.0f - edge_dist / (half_thick + 0.5f));
            const float alpha_f = (static_cast<float>(ring.color.a) / 255.0f) * falloff;
            if (ring.additive) {
                const ClassicRgbaColor dst = surface.get_pixel(x, y);
                surface.set_pixel(x, y, ClassicRgbaColor{
                    clamp_u8(static_cast<float>(dst.r) + static_cast<float>(ring.color.r) * alpha_f),
                    clamp_u8(static_cast<float>(dst.g) + static_cast<float>(ring.color.g) * alpha_f),
                    clamp_u8(static_cast<float>(dst.b) + static_cast<float>(ring.color.b) * alpha_f),
                    dst.a
                });
            } else {
                ClassicRgbaColor src = ring.color;
                src.a = clamp_u8(alpha_f * 255.0f);
                surface.blend_pixel(x, y, src);
            }
        }
    }
}

bool draw_base_geometry_command(
    ClassicRgbaSurface& surface,
    const RenderCommand& cmd,
    float& cam_x,
    float& cam_y) {
    switch (cmd.type) {
        case RenderCommandType::clear:
            surface.clear(cmd.clear.color);
            return true;
        case RenderCommandType::set_camera_offset:
            cam_x = cmd.camera_offset.offset_x;
            cam_y = cmd.camera_offset.offset_y;
            return true;
        case RenderCommandType::draw_rect: {
            const int rx = cmd.rect.x + static_cast<int>(std::round(cam_x));
            const int ry = cmd.rect.y + static_cast<int>(std::round(cam_y));
            if (cmd.rect.filled) {
                surface.fill_rect(rx, ry, cmd.rect.w, cmd.rect.h, cmd.rect.color, cmd.rect.alpha_blend);
            } else {
                surface.stroke_rect(rx, ry, cmd.rect.w, cmd.rect.h, cmd.rect.color, 1);
            }
            return true;
        }
        case RenderCommandType::draw_boss_aura: {
            const int cx = static_cast<int>(std::round(cmd.boss_aura.x + cam_x));
            const int cy = static_cast<int>(std::round(cmd.boss_aura.y + cam_y));
            const float pulse = 0.85f + 0.15f * std::sin(cmd.boss_aura.phase_sec * cmd.boss_aura.pulse_hz * 6.2831853f);
            const int rad = std::max(4, static_cast<int>(std::round(cmd.boss_aura.radius * pulse)));
            ClassicRgbaColor ring = cmd.boss_aura.primary;
            ring.a = clamp_u8(160.0f * std::min(1.0f, cmd.boss_aura.intensity));
            surface.stroke_rect(cx - rad, cy - rad, rad * 2, rad * 2, ring, 1);
            return true;
        }
        case RenderCommandType::draw_sprite_quad: {
            const int w = std::max(2, static_cast<int>(std::round(cmd.sprite_quad.w)));
            const int h = std::max(2, static_cast<int>(std::round(cmd.sprite_quad.h)));
            const int x = static_cast<int>(std::round(cmd.sprite_quad.x - cmd.sprite_quad.anchor_x + cam_x));
            const int y = static_cast<int>(std::round(cmd.sprite_quad.y - cmd.sprite_quad.anchor_y + cam_y));
            surface.fill_rect(x, y, w, h, cmd.sprite_quad.tint, true);
            return true;
        }
        case RenderCommandType::draw_shockwave_ring:
            draw_shockwave_ring_on_surface(surface, cmd.shockwave_ring, cam_x, cam_y);
            return true;
        default:
            return false;
    }
}

void apply_sprite_rim_on_surface(
    ClassicRgbaSurface& surface,
    const RenderSpriteQuadPayload& quad,
    float cam_x,
    float cam_y,
    const RenderSpriteRimSpec& raw_rim) noexcept {
    const RenderSpriteRimSpec rim = sanitize_render_sprite_rim(raw_rim);
    if (!is_sprite_rim_active(rim) || surface.empty()) {
        return;
    }
    const int w = std::max(2, static_cast<int>(std::round(quad.w)));
    const int h = std::max(2, static_cast<int>(std::round(quad.h)));
    const int x0 = static_cast<int>(std::round(quad.x - quad.anchor_x + cam_x));
    const int y0 = static_cast<int>(std::round(quad.y - quad.anchor_y + cam_y));
    const int sx0 = std::max(0, x0);
    const int sy0 = std::max(0, y0);
    const int sx1 = std::min(surface.width, x0 + w);
    const int sy1 = std::min(surface.height, y0 + h);
    if (sx0 >= sx1 || sy0 >= sy1) {
        return;
    }

    const float rad = rim.angle_deg * 0.017453292519943295f;
    const float dir_x = std::cos(rad);
    const float dir_y = std::sin(rad);
    const float tpx = rim.thickness_px;
    const float add_r = rim.r * 255.0f;
    const float add_g = rim.g * 255.0f;
    const float add_b = rim.b * 255.0f;

    for (int py = sy0; py < sy1; ++py) {
        const float dt = static_cast<float>(py - y0) + 0.5f;
        const float db = static_cast<float>(y0 + h - 1 - py) + 0.5f;
        const float min_y = std::min(dt, db);
        for (int px = sx0; px < sx1; ++px) {
            const float dl = static_cast<float>(px - x0) + 0.5f;
            const float dr = static_cast<float>(x0 + w - 1 - px) + 0.5f;
            const float min_x = std::min(dl, dr);
            const float min_d = std::min(min_x, min_y);
            if (min_d >= tpx) {
                continue;
            }
            const float nx = (min_x <= min_y) ? ((dr < dl) ? 1.0f : -1.0f) : 0.0f;
            const float ny = (min_y < min_x) ? ((db < dt) ? 1.0f : -1.0f) : 0.0f;
            const float facing = std::max(0.0f, nx * dir_x + ny * dir_y);
            if (facing <= 0.0001f) {
                continue;
            }
            const float edge_f = std::max(0.0f, std::min(1.0f, (tpx - min_d) / tpx));
            const float w_rim = facing * edge_f * rim.intensity * 0.75f;
            const ClassicRgbaColor dst = surface.get_pixel(px, py);
            surface.set_pixel(px, py, ClassicRgbaColor{
                clamp_u8(static_cast<float>(dst.r) + add_r * w_rim),
                clamp_u8(static_cast<float>(dst.g) + add_g * w_rim),
                clamp_u8(static_cast<float>(dst.b) + add_b * w_rim),
                dst.a
            });
        }
    }
}

void apply_tilt_shift_dof_on_surface(
    ClassicRgbaSurface& surface,
    ClassicRgbaSurface& scratch,
    const RenderPerspectiveCameraSpec& cam,
    const RenderDofBloomSpec& raw_db) noexcept {
    if (cam.dof_strength <= 0.0001f || surface.empty() ||
        scratch.pixels.size() != surface.pixels.size()) {
        return;
    }
    const RenderDofBloomSpec db = sanitize_render_dof_bloom(raw_db);
    std::memcpy(scratch.pixels.data(), surface.pixels.data(), surface.pixels.size());
    const int w = surface.width;
    const int h = surface.height;
    const float inv_h = (h > 0) ? (1.0f / static_cast<float>(h)) : 0.0f;
    const bool use_custom_focal =
        std::fabs(db.focal_y - kHd2dDefaultFocalY) > 0.0001f ||
        std::fabs(cam.dof_focal_distance - 180.0f) <= 0.0001f;
    const float focal_y = use_custom_focal
        ? std::clamp(db.focal_y, kHd2dMinFocalY, kHd2dMaxFocalY)
        : std::clamp((cam.dof_focal_distance - 50.0f) / 450.0f, 0.0f, 1.0f);
    const float half_band = std::clamp(db.focal_band, kHd2dMinFocalBand, kHd2dMaxFocalBand) * 0.22f;
    const float strength = std::clamp(cam.dof_strength, 0.0f, 1.0f);

    for (int y = 0; y < h; ++y) {
        const float uv_y = 1.0f - (static_cast<float>(y) + 0.5f) * inv_h;
        const float focal_diff = std::max(0.0f, std::fabs(uv_y - focal_y) - half_band);
        const float blur_radius = std::clamp(focal_diff * 2.2f, 0.0f, 1.0f) * strength * 3.0f;
        if (blur_radius <= 0.05f) {
            continue;
        }
        const int step = std::max(1, static_cast<int>(std::round(blur_radius)));
        const float t = std::clamp((focal_diff - 0.03f) / (0.45f - 0.03f), 0.0f, 1.0f);
        const float smooth_t = t * t * (3.0f - 2.0f * t);
        const float blend = std::clamp(strength * smooth_t, 0.0f, 1.0f);
        const int ym = std::max(0, y - step);
        const int yp = std::min(h - 1, y + step);
        for (int x = 0; x < w; ++x) {
            const int xm = std::max(0, x - step);
            const int xp = std::min(w - 1, x + step);
            const ClassicRgbaColor c0 = scratch.get_pixel(x, y);
            const ClassicRgbaColor cxp = scratch.get_pixel(xp, y);
            const ClassicRgbaColor cxm = scratch.get_pixel(xm, y);
            const ClassicRgbaColor cyp = scratch.get_pixel(x, yp);
            const ClassicRgbaColor cym = scratch.get_pixel(x, ym);
            const float tap_r = 0.20f * static_cast<float>(c0.r + cxp.r + cxm.r + cyp.r + cym.r);
            const float tap_g = 0.20f * static_cast<float>(c0.g + cxp.g + cxm.g + cyp.g + cym.g);
            const float tap_b = 0.20f * static_cast<float>(c0.b + cxp.b + cxm.b + cyp.b + cym.b);
            const float out_r = static_cast<float>(c0.r) + (tap_r - static_cast<float>(c0.r)) * blend;
            const float out_g = static_cast<float>(c0.g) + (tap_g - static_cast<float>(c0.g)) * blend;
            const float out_b = static_cast<float>(c0.b) + (tap_b - static_cast<float>(c0.b)) * blend;
            surface.set_pixel(x, y, ClassicRgbaColor{clamp_u8(out_r), clamp_u8(out_g), clamp_u8(out_b), c0.a});
        }
    }
}

void apply_soft_threshold_bloom_on_surface(
    ClassicRgbaSurface& surface,
    ClassicRgbaSurface& scratch,
    float bloom_strength,
    const RenderDofBloomSpec& raw_db) noexcept {
    if (surface.empty() || scratch.pixels.size() != surface.pixels.size()) {
        return;
    }
    const RenderDofBloomSpec db = sanitize_render_dof_bloom(raw_db);
    const bool custom_hdr =
        std::fabs(db.bloom_threshold - kHd2dDefaultBloomThreshold) > 0.0001f ||
        std::fabs(db.bloom_knee - kHd2dDefaultBloomKnee) > 0.0001f;
    const float eff_bloom = (bloom_strength > 0.0f) ? bloom_strength : (custom_hdr ? 0.45f : 0.0f);
    if (eff_bloom <= 0.0f) {
        return;
    }
    std::memcpy(scratch.pixels.data(), surface.pixels.data(), surface.pixels.size());
    const int w = surface.width;
    const int h = surface.height;
    const float thresh = std::clamp(db.bloom_threshold, kHd2dMinBloomThreshold, kHd2dMaxBloomThreshold);
    const float knee = std::clamp(db.bloom_knee, kHd2dMinBloomKnee, kHd2dMaxBloomKnee);
    const float gain = eff_bloom * 0.35f * 0.25f;

    auto eval_tap = [thresh, knee](const ClassicRgbaColor& px, float& out_r, float& out_g, float& out_b) noexcept {
        const float cr = static_cast<float>(px.r) / 255.0f;
        const float cg = static_cast<float>(px.g) / 255.0f;
        const float cb = static_cast<float>(px.b) / 255.0f;
        const float br = std::max(cr, std::max(cg, cb));
        float soft = std::clamp(br - thresh + knee, 0.0f, 2.0f * knee);
        soft = (knee > 0.0001f) ? ((soft * soft) / (4.0f * knee)) : 0.0f;
        const float contrib = std::max(soft, br - thresh);
        const float weight = std::clamp(contrib / std::max(br, 0.0001f), 0.0f, 1.0f);
        out_r += static_cast<float>(px.r) * weight;
        out_g += static_cast<float>(px.g) * weight;
        out_b += static_cast<float>(px.b) * weight;
    };

    for (int y = 0; y < h; ++y) {
        const int ym = std::max(0, y - 1);
        const int yp = std::min(h - 1, y + 1);
        for (int x = 0; x < w; ++x) {
            const int xm = std::max(0, x - 1);
            const int xp = std::min(w - 1, x + 1);
            const ClassicRgbaColor c = scratch.get_pixel(x, y);
            float hr = 0.0f;
            float hg = 0.0f;
            float hb = 0.0f;
            eval_tap(scratch.get_pixel(xp, y), hr, hg, hb);
            eval_tap(scratch.get_pixel(xm, y), hr, hg, hb);
            eval_tap(scratch.get_pixel(x, yp), hr, hg, hb);
            eval_tap(scratch.get_pixel(x, ym), hr, hg, hb);
            surface.set_pixel(x, y, ClassicRgbaColor{
                clamp_u8(static_cast<float>(c.r) + hr * gain),
                clamp_u8(static_cast<float>(c.g) + hg * gain),
                clamp_u8(static_cast<float>(c.b) + hb * gain),
                c.a
            });
        }
    }
}

void apply_color_grade_on_surface(
    ClassicRgbaSurface& surface,
    const RenderColorGradeSpec& raw_cg) noexcept {
    const RenderColorGradeSpec cg = sanitize_render_color_grade(raw_cg);
    if (!is_color_grade_active(cg) || surface.empty()) {
        return;
    }
    const int w = surface.width;
    const int h = surface.height;
    const float inv_w = (w > 0) ? (1.0f / static_cast<float>(w)) : 0.0f;
    const float inv_h = (h > 0) ? (1.0f / static_cast<float>(h)) : 0.0f;
    const bool has_shadow_tint =
        std::fabs(cg.shadow_tint_r - 1.0f) > 0.0001f ||
        std::fabs(cg.shadow_tint_g - 1.0f) > 0.0001f ||
        std::fabs(cg.shadow_tint_b - 1.0f) > 0.0001f;
    const bool has_saturation = std::fabs(cg.saturation - 1.0f) > 0.0001f;
    const bool has_contrast = std::fabs(cg.contrast - 1.0f) > 0.0001f;
    const bool has_vignette = cg.vignette_strength > 0.0001f;

    for (int y = 0; y < h; ++y) {
        const float uv_y = 1.0f - (static_cast<float>(y) + 0.5f) * inv_h;
        const float dy = uv_y - 0.5f;
        for (int x = 0; x < w; ++x) {
            const ClassicRgbaColor px = surface.get_pixel(x, y);
            float r = static_cast<float>(px.r) / 255.0f;
            float g = static_cast<float>(px.g) / 255.0f;
            float b = static_cast<float>(px.b) / 255.0f;

            if (has_shadow_tint) {
                const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                const float st = std::clamp((0.72f - luma) / (0.72f - 0.05f), 0.0f, 1.0f);
                const float shadow_w = st * st * (3.0f - 2.0f * st) * 0.72f;
                r = r + (r * cg.shadow_tint_r - r) * shadow_w;
                g = g + (g * cg.shadow_tint_g - g) * shadow_w;
                b = b + (b * cg.shadow_tint_b - b) * shadow_w;
            }
            if (has_saturation) {
                const float sat_luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                const float max_ch = std::max(r, std::max(g, b));
                const float min_ch = std::min(r, std::min(g, b));
                const float cur_chroma = max_ch - min_ch;
                const float sat_gain = (cg.saturation >= 1.0f)
                    ? (1.0f + (cg.saturation - 1.0f) * (1.0f - 0.35f * cur_chroma))
                    : cg.saturation;
                r = std::clamp(sat_luma + (r - sat_luma) * sat_gain, 0.0f, 1.0f);
                g = std::clamp(sat_luma + (g - sat_luma) * sat_gain, 0.0f, 1.0f);
                b = std::clamp(sat_luma + (b - sat_luma) * sat_gain, 0.0f, 1.0f);
            }
            if (has_contrast) {
                r = std::clamp((r - 0.5f) * cg.contrast + 0.5f, 0.0f, 1.0f);
                g = std::clamp((g - 0.5f) * cg.contrast + 0.5f, 0.0f, 1.0f);
                b = std::clamp((b - 0.5f) * cg.contrast + 0.5f, 0.0f, 1.0f);
            }
            if (has_vignette) {
                const float uv_x = (static_cast<float>(x) + 0.5f) * inv_w;
                const float dx = uv_x - 0.5f;
                const float r2 = std::clamp((dx * dx + dy * dy) * 2.0f, 0.0f, 1.0f);
                const float vt = std::clamp((r2 - 0.18f) / (1.0f - 0.18f), 0.0f, 1.0f);
                const float vsmooth = vt * vt * (3.0f - 2.0f * vt);
                const float vig_mask = std::clamp(1.0f - cg.vignette_strength * vsmooth, 0.0f, 1.0f);
                r *= vig_mask;
                g *= vig_mask;
                b *= vig_mask;
            }
            surface.set_pixel(x, y, ClassicRgbaColor{
                clamp_u8(r * 255.0f),
                clamp_u8(g * 255.0f),
                clamp_u8(b * 255.0f),
                px.a
            });
        }
    }
}

void apply_atmosphere_on_surface(
    ClassicRgbaSurface& surface,
    const EnvironmentLightingState& env,
    const RenderAtmosphereSpec& raw_at) noexcept {
    const RenderAtmosphereSpec at = sanitize_render_atmosphere(raw_at);
    if (!is_atmosphere_active(at) || surface.empty()) {
        return;
    }
    const int w = surface.width;
    const int h = surface.height;
    const float inv_w = (w > 0) ? (1.0f / static_cast<float>(w)) : 0.0f;
    const float inv_h = (h > 0) ? (1.0f / static_cast<float>(h)) : 0.0f;
    const RenderHorizonFogColor fog_rgb = compute_hd2d_horizon_fog_color(env);
    const float sky_r = std::clamp(fog_rgb.r * 0.92f, 0.0f, 1.0f);
    const float sky_g = std::clamp(fog_rgb.g * 0.98f, 0.0f, 1.0f);
    const float sky_b = std::clamp(fog_rgb.b * 1.08f, 0.0f, 1.0f);
    const float shaft_col_r = std::clamp(fog_rgb.r * 0.65f + 0.35f, 0.0f, 1.0f);
    const float shaft_col_g = std::clamp(fog_rgb.g * 0.65f + 0.34f, 0.0f, 1.0f);
    const float shaft_col_b = std::clamp(fog_rgb.b * 0.65f + 0.28f, 0.0f, 1.0f);

    constexpr float kDegToRad = 0.017453292519943295f;
    const float az_rad = at.sun_azimuth_deg * kDegToRad;
    const float cos_az = std::cos(az_rad);
    const float origin_x = 0.5f + 0.42f * cos_az;
    const float origin_y = 0.96f;
    const float bx_raw = -cos_az * 0.65f;
    const float by_raw = -0.76f;
    const float b_inv_len = 1.0f / std::sqrt(bx_raw * bx_raw + by_raw * by_raw);
    const float beam_dx = bx_raw * b_inv_len;
    const float beam_dy = by_raw * b_inv_len;
    const float sheen_cx = 0.5f + 0.18f * cos_az;
    const float sheen_cy = 0.34f;

    const bool has_sky = at.sky_horizon_mix > 0.0001f;
    const bool has_shafts = at.sun_shaft_intensity > 0.0001f;
    const bool has_sheen = at.weather_sheen > 0.0001f;
    auto smooth01 = [](float edge0, float edge1, float x) noexcept {
        const float span = edge1 - edge0;
        const float t = std::clamp((span > 0.0f) ? ((x - edge0) / span) : ((edge0 - x) / (-span)), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };

    for (int y = 0; y < h; ++y) {
        const float uv_y = 1.0f - (static_cast<float>(y) + 0.5f) * inv_h;
        const float sky_w = has_sky ? (smooth01(0.42f, 1.0f, uv_y) * at.sky_horizon_mix * 0.62f) : 0.0f;
        const float shaft_vy = has_shafts ? smooth01(0.05f, 0.65f, uv_y) : 0.0f;
        const float sheen_vy = has_sheen ? (1.0f - smooth01(0.12f, 0.75f, uv_y)) : 0.0f;
        for (int x = 0; x < w; ++x) {
            const float uv_x = (static_cast<float>(x) + 0.5f) * inv_w;
            const ClassicRgbaColor px = surface.get_pixel(x, y);
            float r = static_cast<float>(px.r) / 255.0f;
            float g = static_cast<float>(px.g) / 255.0f;
            float b = static_cast<float>(px.b) / 255.0f;

            if (has_sky && sky_w > 0.0f) {
                r += (sky_r - r) * sky_w;
                g += (sky_g - g) * sky_w;
                b += (sky_b - b) * sky_w;
            }
            if (has_shafts && shaft_vy > 0.0f) {
                const float dx = uv_x - origin_x;
                const float dy = uv_y - origin_y;
                const float along = std::clamp(dx * beam_dx + dy * beam_dy, 0.0f, 1.25f);
                const float perp = std::fabs(dx * (-beam_dy) + dy * beam_dx);
                const float bw = 0.10f + 0.28f * along;
                const float core = std::exp(-(perp * perp) / std::max(bw * bw * 0.5f, 0.001f));
                const float rays = 0.72f + 0.28f * std::sin(
                    (uv_x * beam_dy - uv_y * beam_dx) * 34.0f + at.sun_azimuth_deg * 0.05f);
                const float falloff = (1.0f - smooth01(0.05f, 1.25f, along)) * shaft_vy;
                const float mask = std::clamp(core * rays * falloff * at.sun_shaft_intensity * 0.42f, 0.0f, 0.55f);
                r = std::clamp(r + shaft_col_r * mask, 0.0f, 1.0f);
                g = std::clamp(g + shaft_col_g * mask, 0.0f, 1.0f);
                b = std::clamp(b + shaft_col_b * mask, 0.0f, 1.0f);
            }
            if (has_sheen && sheen_vy > 0.0f) {
                const float sdx = uv_x - sheen_cx;
                const float sdy = (uv_y - sheen_cy) * 1.8f;
                const float sz = std::exp(-(sdx * sdx + sdy * sdy) * 5.2f) * sheen_vy;
                const float turf_luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                const float lift = std::clamp(sz * (0.25f + 0.75f * turf_luma) * at.weather_sheen * 0.36f, 0.0f, 0.45f);
                r = std::clamp(r + 0.78f * lift, 0.0f, 1.0f);
                g = std::clamp(g + 0.90f * lift, 0.0f, 1.0f);
                b = std::clamp(b + 1.00f * lift, 0.0f, 1.0f);
            }
            surface.set_pixel(x, y, ClassicRgbaColor{
                clamp_u8(r * 255.0f),
                clamp_u8(g * 255.0f),
                clamp_u8(b * 255.0f),
                px.a
            });
        }
    }
}

void draw_ground_shadow_on_surface(
    ClassicRgbaSurface& surface,
    const RenderBillboardShadowSpec& shadow,
    float shadow_softness = 0.0f) noexcept {
    if (shadow.opacity <= 0.001f || surface.empty()) {
        return;
    }
    const float soft = std::isfinite(shadow_softness)
        ? std::max(0.0f, std::min(1.0f, shadow_softness))
        : 0.0f;
    const bool use_soft = soft > 0.0001f;
    const float pad_scale = use_soft ? (1.0f + soft * 0.50f) : 1.0f;
    const float d2_limit = use_soft ? (1.0f + soft * 1.25f) : 1.0f;
    const int rx = std::max(1, static_cast<int>(std::ceil(shadow.radius_x * pad_scale)));
    const int ry = std::max(1, static_cast<int>(std::ceil(shadow.radius_y * pad_scale)));
    const int cx = static_cast<int>(std::round(shadow.ground_x));
    const int cy = static_cast<int>(std::round(shadow.ground_y));
    const float inv_rx = 1.0f / std::max(1.0f, shadow.radius_x);
    const float inv_ry = 1.0f / std::max(1.0f, shadow.radius_y);
    const int w = surface.width;
    const int h = surface.height;

    for (int dy = -ry; dy <= ry; ++dy) {
        const int py = cy + dy;
        if (py < 0 || py >= h) {
            continue;
        }
        const float ny = static_cast<float>(dy) * inv_ry;
        for (int dx = -rx; dx <= rx; ++dx) {
            const int px = cx + dx;
            if (px < 0 || px >= w) {
                continue;
            }
            const float nx = static_cast<float>(dx) * inv_rx - ny * shadow.tilt_skew;
            const float d2 = nx * nx + ny * ny;
            if (d2 >= d2_limit) {
                continue;
            }
            float falloff = 1.0f - d2;
            if (use_soft) {
                const float hard_w = std::max(0.0f, 1.0f - d2);
                const float soft_t = std::max(0.0f, std::min(1.0f, 1.0f - d2 / d2_limit));
                const float soft_w = soft_t * soft_t * (3.0f - 2.0f * soft_t) * (1.0f - 0.15f * soft);
                falloff = hard_w + (soft_w - hard_w) * soft;
            }
            const float alpha_f = falloff * shadow.opacity;
            const std::uint8_t alpha_u8 = clamp_u8(alpha_f * 255.0f);
            if (alpha_u8 > 0u) {
                surface.blend_pixel(px, py, ClassicRgbaColor{8u, 14u, 10u, alpha_u8});
            }
        }
    }
}

void insertion_sort_hd2d_sprites(
    const RenderCommand** items,
    std::size_t count) noexcept {
    auto sprite_ground_y = [](const RenderCommand* c) noexcept -> float {
        const RenderSpriteQuadPayload& q = c->sprite_quad;
        return q.y + (std::max(2.0f, q.h) - q.anchor_y);
    };
    for (std::size_t i = 1u; i < count; ++i) {
        const RenderCommand* key = items[i];
        const std::uint16_t key_layer = key->sort_layer;
        const float key_y = sprite_ground_y(key);
        std::size_t j = i;
        while (j > 0u) {
            const RenderCommand* prev = items[j - 1u];
            const float prev_y = sprite_ground_y(prev);
            const bool prev_after =
                (prev->sort_layer > key_layer) ||
                (prev->sort_layer == key_layer && prev_y > key_y);
            if (!prev_after) {
                break;
            }
            items[j] = prev;
            --j;
        }
        items[j] = key;
    }
}

} // namespace

RenderHorizonFogColor compute_hd2d_horizon_fog_color(
    const EnvironmentLightingState& env) noexcept {
    auto clamp01_f = [](float v) noexcept -> float {
        return std::isfinite(v) ? std::max(0.0f, std::min(1.0f, v)) : 0.0f;
    };
    const float ar = std::isfinite(env.ambient_r) ? std::max(0.0f, std::min(1.5f, env.ambient_r)) : 1.0f;
    const float ag = std::isfinite(env.ambient_g) ? std::max(0.0f, std::min(1.5f, env.ambient_g)) : 1.0f;
    const float ab = std::isfinite(env.ambient_b) ? std::max(0.0f, std::min(1.5f, env.ambient_b)) : 1.0f;
    float r = clamp01_f(0.76f * ar);
    float g = clamp01_f(0.84f * ag);
    float b = clamp01_f(0.94f * ab);
    if (env.desaturate > 0.001f && std::isfinite(env.desaturate)) {
        const float d = clamp01_f(env.desaturate) * 0.65f;
        const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        r = r + (luma - r) * d;
        g = g + (luma - g) * d;
        b = b + (luma - b) * d;
    }
    return RenderHorizonFogColor{clamp01_f(r), clamp01_f(g), clamp01_f(b)};
}

RenderBillboardShadowSpec compute_hd2d_billboard_shadow(
    const RenderSpriteQuadPayload& quad,
    std::uint16_t sort_layer,
    const RenderPerspectiveCameraSpec& cam,
    float cam_x,
    float cam_y) noexcept {
    RenderBillboardShadowSpec s{};
    const float w = std::max(2.0f, quad.w);
    const float h = std::max(2.0f, quad.h);
    const float feet_y = quad.y + (h - quad.anchor_y) + cam_y + 1.0f;
    const float center_x = quad.x + (0.5f * w - quad.anchor_x) + cam_x;
    const float tilt_norm = std::max(0.0f, std::min(1.0f, cam.pitch_tilt_deg / 45.0f));
    const float strength = std::max(0.0f, std::min(1.0f, cam.ground_shadow_strength));
    s.ground_x = center_x;
    s.ground_y = feet_y;
    s.radius_x = std::max(2.0f, w * 0.42f);
    s.radius_y = std::max(1.5f, h * (0.16f + 0.14f * tilt_norm));
    s.opacity = strength * 0.55f;
    s.tilt_skew = tilt_norm * 0.25f;
    s.sort_layer = sort_layer;
    return s;
}

// ---------------------------------------------------------------------------
// RenderCommandList (FrameScratchArena-backed)
// ---------------------------------------------------------------------------

RenderCommandList::RenderCommandList(FrameScratchArena& arena, std::size_t chunk_capacity) noexcept
    : arena_(&arena),
      chunk_capacity_(chunk_capacity > 0u ? chunk_capacity : kDefaultRenderCommandChunkCapacity) {}

void RenderCommandList::reset() noexcept {
    head_ = nullptr;
    tail_ = nullptr;
    total_count_ = 0u;
    chunk_count_ = 0u;
}

RenderCommandChunk* RenderCommandList::allocate_chunk() noexcept {
    if (arena_ == nullptr) {
        return nullptr;
    }
    RenderCommandChunk* chunk = arena_->emplace<RenderCommandChunk>();
    if (chunk == nullptr) {
        return nullptr;
    }
    RenderCommand* items = arena_->allocate_array<RenderCommand>(chunk_capacity_, kCacheLineBytes);
    if (items == nullptr) {
        return nullptr;
    }
    chunk->items = items;
    chunk->count = 0u;
    chunk->capacity = static_cast<std::uint32_t>(chunk_capacity_);
    chunk->next = nullptr;
    if (tail_ == nullptr) {
        head_ = chunk;
        tail_ = chunk;
    } else {
        tail_->next = chunk;
        tail_ = chunk;
    }
    ++chunk_count_;
    return chunk;
}

bool RenderCommandList::push(const RenderCommand& cmd) noexcept {
    if (tail_ == nullptr || tail_->count >= tail_->capacity) {
        if (allocate_chunk() == nullptr) {
            return false;
        }
    }
    tail_->items[tail_->count++] = cmd;
    ++total_count_;
    return true;
}

bool RenderCommandList::push_clear(ClassicRgbaColor color) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::clear;
    cmd.clear = RenderClearPayload{color};
    return push(cmd);
}

bool RenderCommandList::push_rect(
    int x,
    int y,
    int w,
    int h,
    ClassicRgbaColor color,
    bool filled,
    bool alpha_blend) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::draw_rect;
    cmd.rect = RenderRectPayload{x, y, w, h, color, filled, alpha_blend};
    return push(cmd);
}

bool RenderCommandList::push_sprite_quad(
    const RenderSpriteQuadPayload& payload,
    std::uint16_t sort_layer) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::draw_sprite_quad;
    cmd.sort_layer = sort_layer;
    cmd.sprite_quad = payload;
    return push(cmd);
}

bool RenderCommandList::push_environment_lighting(const EnvironmentLightingState& lighting) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_environment_lighting;
    cmd.lighting = lighting;
    return push(cmd);
}

bool RenderCommandList::push_point_light(const RenderPointLightPayload& light) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::add_point_light;
    cmd.point_light = light;
    return push(cmd);
}

bool RenderCommandList::push_particle(const RenderParticlePayload& particle) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::draw_particle;
    cmd.particle = particle;
    return push(cmd);
}

bool RenderCommandList::push_boss_aura(const RenderBossAuraPayload& aura) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::draw_boss_aura;
    cmd.boss_aura = aura;
    return push(cmd);
}

bool RenderCommandList::push_camera_offset(float offset_x, float offset_y, float zoom_bias) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_camera_offset;
    cmd.camera_offset = RenderCameraOffsetPayload{offset_x, offset_y, zoom_bias};
    return push(cmd);
}

bool RenderCommandList::push_shader_params(const ClassicShaderPreset& preset) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_shader_params;
    cmd.shader_params = RenderShaderParamsPayload{
        preset.id,
        preset.scanline_strength,
        preset.mask_strength,
        preset.curvature,
        preset.bloom_strength,
        preset.gamma,
        preset.saturation,
        preset.warmth,
        preset.vignette_strength
    };
    return push(cmd);
}

bool RenderCommandList::push_spot_light(const RenderSpotLightPayload& spot) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::add_spot_light;
    cmd.spot_light = spot;
    return push(cmd);
}

bool RenderCommandList::push_shockwave_ring(const RenderShockwaveRingPayload& ring) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::draw_shockwave_ring;
    cmd.shockwave_ring = ring;
    return push(cmd);
}

bool RenderCommandList::push_custom_uniforms(const RenderCustomUniformsPayload& uniforms) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_custom_uniforms;
    cmd.custom_uniforms = uniforms;
    return push(cmd);
}

bool RenderCommandList::push_perspective_camera(const RenderPerspectiveCameraSpec& spec) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_perspective_camera;
    cmd.perspective_camera = sanitize_render_perspective_camera(spec);
    return push(cmd);
}

bool RenderCommandList::push_sprite_rim(const RenderSpriteRimSpec& spec) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_sprite_rim;
    cmd.sprite_rim = sanitize_render_sprite_rim(spec);
    return push(cmd);
}

bool RenderCommandList::push_dof_bloom(const RenderDofBloomSpec& spec) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_dof_bloom;
    cmd.dof_bloom = sanitize_render_dof_bloom(spec);
    return push(cmd);
}

bool RenderCommandList::push_color_grade(const RenderColorGradeSpec& spec) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_color_grade;
    cmd.color_grade = sanitize_render_color_grade(spec);
    return push(cmd);
}

bool RenderCommandList::push_atmosphere(const RenderAtmosphereSpec& spec) noexcept {
    RenderCommand cmd;
    cmd.type = RenderCommandType::set_atmosphere;
    cmd.atmosphere = sanitize_render_atmosphere(spec);
    return push(cmd);
}

void populate_render_commands(
    const PresentationEcsWorld& ecs,
    RenderCommandList& out_commands,
    int canvas_w,
    int canvas_h,
    ClassicRgbaColor pitch_clear_color) {
    out_commands.push_clear(pitch_clear_color);

    const RenderLayerMask layers = ecs.render_layers();
    const CameraImpulse cam = ecs.active_camera_impulse();
    EnvironmentLightingState env = ecs.active_environment_lighting();
    if (!layers.weather) {
        env.ambient_r = 1.0f;
        env.ambient_g = 1.0f;
        env.ambient_b = 1.0f;
        env.ambient_intensity = 1.0f;
        env.desaturate = 0.0f;
        env.vignette_boost = 0.0f;
    }
    const float cam_total_x = cam.shake_x + ecs.camera_pan_x();
    const float cam_total_y = cam.shake_y + ecs.camera_pan_y();
    out_commands.push_camera_offset(cam_total_x, cam_total_y, ecs.camera_zoom_bias() - 1.0f);
    if (is_hd2d_camera_active(ecs.hd2d_camera())) {
        out_commands.push_perspective_camera(ecs.hd2d_camera());
    }
    if (is_sprite_rim_active(ecs.sprite_rim())) {
        out_commands.push_sprite_rim(ecs.sprite_rim());
    }
    if (is_dof_bloom_active(ecs.dof_bloom())) {
        out_commands.push_dof_bloom(ecs.dof_bloom());
    }
    if (is_color_grade_active(ecs.color_grade())) {
        out_commands.push_color_grade(ecs.color_grade());
    }
    if (is_atmosphere_active(ecs.atmosphere())) {
        out_commands.push_atmosphere(ecs.atmosphere());
    }
    out_commands.push_environment_lighting(env);

    float ball_u = 0.5f;
    float ball_v = 0.5f;
    if (const auto ball_tx = ecs.transforms().read(kBallEntityId)) {
        ball_u = std::max(0.0f, std::min(1.0f, ball_tx->x / kClassicPitchWidthPx));
        ball_v = std::max(0.0f, std::min(1.0f, 1.0f - (ball_tx->y / kClassicPitchHeightPx)));
    }
    float max_aura_intensity = 0.0f;
    const auto& boss_auras_for_uniform = ecs.boss_auras();
    for (std::size_t i = 0u; i < boss_auras_for_uniform.size(); ++i) {
        if (boss_auras_for_uniform.active[i] != 0u) {
            max_aura_intensity = std::max(max_aura_intensity, boss_auras_for_uniform.intensity[i]);
        }
    }
    const float boss_intensity = layers.custom_shader
        ? std::max(0.0f, std::min(1.0f, std::max(max_aura_intensity * 0.5f, env.flash_alpha)))
        : 0.0f;
    const ShaderUniformTuning tuning = layers.custom_shader
        ? ecs.shader_tuning()
        : ShaderUniformTuning{};
    out_commands.push_custom_uniforms(RenderCustomUniformsPayload{
        static_cast<float>(ecs.sync_count()) / 60.0f,
        ball_u,
        ball_v,
        cam.shake_x,
        cam.shake_y,
        boss_intensity,
        tuning.bloom_boost,
        tuning.vignette_strength,
        tuning.grade_warmth,
        layers.custom_shader
    });

    // Pitch chalk lines (visual presentation geometry).
    if (canvas_w > 32 && canvas_h > 32) {
        const ClassicRgbaColor line_color{236u, 244u, 236u, 180u};
        out_commands.push_rect(16, 24, canvas_w - 32, canvas_h - 48, line_color, false, true);
        out_commands.push_rect(canvas_w / 2 - 1, 24, 2, canvas_h - 48, line_color, true, true);
    }

    const auto& auras = ecs.boss_auras();
    for (std::size_t i = 0u; i < auras.size(); ++i) {
        if (auras.active[i] == 0u) {
            continue;
        }
        const auto tx = ecs.transforms().read(auras.entities[i]);
        if (!tx.has_value()) {
            continue;
        }
        out_commands.push_boss_aura(RenderBossAuraPayload{
            tx->x, tx->y, auras.radius[i], auras.intensity[i], auras.phase_sec[i], auras.pulse_hz[i],
            ClassicRgbaColor::from_rgba_u32(auras.primary_rgba[i]),
            ClassicRgbaColor::from_rgba_u32(auras.secondary_rgba[i])
        });
    }

    const auto& sprites = ecs.sprites();
    for (std::size_t i = 0u; i < sprites.size(); ++i) {
        if (sprites.visible[i] == 0u) {
            continue;
        }
        const auto tx = ecs.transforms().read(sprites.entities[i]);
        if (!tx.has_value()) {
            continue;
        }
        out_commands.push_sprite_quad(RenderSpriteQuadPayload{
            tx->x, tx->y,
            sprites.width[i] * tx->scale_x,
            sprites.height[i] * tx->scale_y,
            sprites.anchor_x[i],
            sprites.anchor_y[i],
            sprites.sprite_key_hash[i],
            ClassicRgbaColor::from_rgba_u32(sprites.tint_rgba[i]),
            sprites.team_id[i],
            sprites.flip_x[i] != 0u,
            sprites.flip_y[i] != 0u
        }, tx->z_layer);
    }

    if (layers.lights) {
        const auto& lights = ecs.point_lights();
        for (std::size_t i = 0u; i < lights.size(); ++i) {
            if (lights.active[i] == 0u) {
                continue;
            }
            const auto tx = ecs.transforms().read(lights.entities[i]);
            const float base_x = tx.has_value() ? tx->x : 0.0f;
            const float base_y = tx.has_value() ? tx->y : 0.0f;
            out_commands.push_point_light(RenderPointLightPayload{
                base_x + lights.offset_x[i],
                base_y + lights.offset_y[i],
                lights.radius[i],
                lights.intensity[i],
                lights.r[i],
                lights.g[i],
                lights.b[i]
            });
        }

        const auto& spots = ecs.spot_lights();
        for (std::size_t i = 0u; i < spots.size(); ++i) {
            if (spots.active[i] == 0u) {
                continue;
            }
            if (!layers.weather &&
                spots.entities[i] >= kStadiumFloodlightEntityBase &&
                spots.entities[i] < (kStadiumFloodlightEntityBase + 4u)) {
                continue;
            }
            const auto tx = ecs.transforms().read(spots.entities[i]);
            const float base_x = tx.has_value() ? tx->x : 0.0f;
            const float base_y = tx.has_value() ? tx->y : 0.0f;
            const float outer_angle = std::max(0.02f, std::min(1.55f, spots.cone_half_angle_rad[i]));
            const float soft = std::max(0.0f, std::min(1.0f, spots.softness[i]));
            const float inner_angle = outer_angle * (1.0f - soft * 0.65f);
            out_commands.push_spot_light(RenderSpotLightPayload{
                base_x + spots.offset_x[i],
                base_y + spots.offset_y[i],
                std::cos(spots.direction_rad[i]),
                std::sin(spots.direction_rad[i]),
                std::cos(inner_angle),
                std::cos(outer_angle),
                spots.range[i],
                spots.intensity[i],
                spots.r[i],
                spots.g[i],
                spots.b[i]
            });
        }
    }

    if (layers.shockwaves) {
        const auto& rings = ecs.shockwave_rings();
        for (std::size_t i = 0u; i < rings.size(); ++i) {
            const float life = std::max(rings.lifetime_sec[i], 0.001f);
            const float t = std::max(0.0f, std::min(1.0f, rings.age_sec[i] / life));
            const float radius = rings.radius_start[i] + (rings.radius_end[i] - rings.radius_start[i]) * t;
            ClassicRgbaColor col = unpack_rrggbbaa(rings.color_rgba[i], 1.0f - t);
            out_commands.push_shockwave_ring(RenderShockwaveRingPayload{
                rings.x[i],
                rings.y[i],
                radius,
                rings.thickness_px[i],
                col,
                rings.additive[i] != 0u
            });
        }
    }

    if (layers.particles) {
        const StadiumWeatherKind wkind = ecs.weather_state().kind;
        const bool weather_has_ambient_drops =
            (wkind == StadiumWeatherKind::stadium_rain || wkind == StadiumWeatherKind::stadium_snow);
        const auto& parts = ecs.particles();
        for (std::size_t i = 0u; i < parts.size(); ++i) {
            if (!layers.weather && weather_has_ambient_drops && parts.additive[i] == 0u) {
                continue;
            }
            const float life = std::max(parts.lifetime_sec[i], 0.001f);
            const float t = std::max(0.0f, std::min(1.0f, parts.age_sec[i] / life));
            ClassicRgbaColor color = lerp_rgba(parts.color_start_rgba[i], parts.color_end_rgba[i], t);
            color = unpack_rrggbbaa(color.to_rgba32_u32(), 1.0f - t);
            // Re-pack explicitly because lerp_rgba returns RGBA components.
            color.a = clamp_u8(255.0f * (1.0f - t));
            out_commands.push_particle(RenderParticlePayload{
                parts.x[i],
                parts.y[i],
                parts.size_px[i],
                color,
                parts.additive[i] != 0u
            });
        }
    }
}

// ---------------------------------------------------------------------------
// SoftwareRenderBackend
// ---------------------------------------------------------------------------

RenderBackendCapabilities SoftwareRenderBackend::capabilities() const {
    return RenderBackendCapabilities{
        RenderBackendKind::software_reference,
        false,
        false,
        false,
        "Pure C++17 ClassicRgbaSurface software reference renderer"
    };
}

bool SoftwareRenderBackend::initialize(int width, int height, ClassicPixelFormat format) {
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096) {
        return false;
    }
    width_ = width;
    height_ = height;
    format_ = format;
    surface_ = ClassicRgbaSurface::create(width, height, format);
    fx_scratch_surface_ = ClassicRgbaSurface::create(width, height, format);
    lighting_row_scratch_.assign(static_cast<std::size_t>(width), ClassicRgbaColor{});
    post_surface_active_ = false;
    return !surface_.empty();
}

bool SoftwareRenderBackend::resize(int width, int height) {
    return initialize(width, height, format_);
}

bool SoftwareRenderBackend::set_shader_preset(const ClassicShaderPreset& preset) {
    try {
        validate_classic_shader_preset(preset);
    } catch (...) {
        return false;
    }
    shader_preset_ = preset;
    return true;
}

void SoftwareRenderBackend::apply_lighting_and_particles(
    const EnvironmentLightingState& env,
    const RenderPointLightPayload* lights,
    std::size_t light_count,
    const RenderSpotLightPayload* spot_lights,
    std::size_t spot_light_count,
    const RenderParticlePayload* particles,
    std::size_t particle_count,
    float cam_x,
    float cam_y) {
    const bool need_horizon_fog = last_perspective_camera_.horizon_fog_density > 0.0001f;
    const bool need_hd2d_contrast = std::abs(last_perspective_camera_.ambient_contrast - 1.0f) > 0.0001f;
    const bool need_env_pass =
        std::abs(env.ambient_r - 1.0f) > 0.001f ||
        std::abs(env.ambient_g - 1.0f) > 0.001f ||
        std::abs(env.ambient_b - 1.0f) > 0.001f ||
        std::abs(env.ambient_intensity - 1.0f) > 0.001f ||
        env.flash_alpha > 0.001f ||
        env.vignette_boost > 0.001f ||
        env.desaturate > 0.001f ||
        env.chromatic_pulse > 0.001f ||
        env.contrast_boost > 0.001f ||
        need_horizon_fog ||
        need_hd2d_contrast ||
        light_count > 0u ||
        spot_light_count > 0u;

    if (need_env_pass) {
        const float inv_w = width_ > 0 ? (1.0f / static_cast<float>(width_)) : 0.0f;
        const float inv_h = height_ > 0 ? (1.0f / static_cast<float>(height_)) : 0.0f;
        const float amb_r = env.ambient_r * env.ambient_intensity;
        const float amb_g = env.ambient_g * env.ambient_intensity;
        const float amb_b = env.ambient_b * env.ambient_intensity;
        const RenderHorizonFogColor fog_rgb = compute_hd2d_horizon_fog_color(env);
        const float fog_density = need_horizon_fog
            ? std::max(0.0f, std::min(1.0f, last_perspective_camera_.horizon_fog_density))
            : 0.0f;
        const bool do_chromatic =
            env.chromatic_pulse > 0.001f &&
            width_ > 4 &&
            lighting_row_scratch_.size() >= static_cast<std::size_t>(width_);

        for (int y = 0; y < height_; ++y) {
            const float ny = (static_cast<float>(y) + 0.5f) * inv_h - 0.5f;
            const float uv_y_top = 1.0f - (static_cast<float>(y) + 0.5f) * inv_h;
            const float fog_t = std::max(0.0f, std::min(1.0f, (uv_y_top - 0.25f) / 0.75f));
            const float fog_smooth = fog_t * fog_t * (3.0f - 2.0f * fog_t);
            const float fog_w = need_horizon_fog ? (fog_smooth * fog_density * 0.55f) : 0.0f;
            if (do_chromatic) {
                for (int sx = 0; sx < width_; ++sx) {
                    lighting_row_scratch_[static_cast<std::size_t>(sx)] = surface_.get_pixel(sx, y);
                }
            }
            for (int x = 0; x < width_; ++x) {
                ClassicRgbaColor px =
                    do_chromatic
                        ? lighting_row_scratch_[static_cast<std::size_t>(x)]
                        : surface_.get_pixel(x, y);
                float lr = amb_r;
                float lg = amb_g;
                float lb = amb_b;

                for (std::size_t li = 0u; li < light_count; ++li) {
                    const RenderPointLightPayload& pl = lights[li];
                    if (pl.radius <= 0.5f || pl.intensity <= 0.0f) {
                        continue;
                    }
                    const float dx = static_cast<float>(x) - (pl.x + cam_x);
                    const float dy = static_cast<float>(y) - (pl.y + cam_y);
                    const float dist2 = dx * dx + dy * dy;
                    const float r2 = pl.radius * pl.radius;
                    if (dist2 < r2) {
                        const float falloff = 1.0f - std::sqrt(dist2) / pl.radius;
                        const float atten = falloff * falloff * pl.intensity;
                        lr += pl.r * atten;
                        lg += pl.g * atten;
                        lb += pl.b * atten;
                    }
                }

                for (std::size_t si = 0u; si < spot_light_count; ++si) {
                    const RenderSpotLightPayload& sl = spot_lights[si];
                    if (sl.range <= 0.5f || sl.intensity <= 0.0f) {
                        continue;
                    }
                    const float dx = static_cast<float>(x) - (sl.x + cam_x);
                    const float dy = static_cast<float>(y) - (sl.y + cam_y);
                    const float dist2 = dx * dx + dy * dy;
                    const float r2 = sl.range * sl.range;
                    if (dist2 < r2) {
                        const float dist = std::sqrt(dist2);
                        const float radial = 1.0f - dist / sl.range;
                        const float radial_atten = radial * radial;
                        float cone_atten = 1.0f;
                        if (dist > 0.001f) {
                            const float cos_theta = (dx * sl.dir_x + dy * sl.dir_y) / dist;
                            const float denom = std::max(sl.cos_inner - sl.cos_outer, 0.0001f);
                            const float t = std::max(0.0f, std::min(1.0f, (cos_theta - sl.cos_outer) / denom));
                            cone_atten = t * t * (3.0f - 2.0f * t);
                        }
                        const float atten = radial_atten * cone_atten * sl.intensity;
                        lr += sl.r * atten;
                        lg += sl.g * atten;
                        lb += sl.b * atten;
                    }
                }

                float base_r = static_cast<float>(px.r);
                float base_b = static_cast<float>(px.b);
                if (do_chromatic) {
                    const float cp = std::min(1.0f, env.chromatic_pulse);
                    const float nx_c = (static_cast<float>(x) + 0.5f) * inv_w - 0.5f;
                    const float edge = std::min(1.0f, std::abs(nx_c) * 2.0f);
                    const int shift = std::max(1, static_cast<int>(std::round(cp * (1.0f + 3.0f * edge))));
                    const int xr = std::max(0, std::min(width_ - 1, x - shift));
                    const int xb = std::max(0, std::min(width_ - 1, x + shift));
                    const float mix_c = std::min(0.85f, cp * (0.35f + 0.65f * edge));
                    base_r = base_r * (1.0f - mix_c) +
                             static_cast<float>(lighting_row_scratch_[static_cast<std::size_t>(xr)].r) * mix_c;
                    base_b = base_b * (1.0f - mix_c) +
                             static_cast<float>(lighting_row_scratch_[static_cast<std::size_t>(xb)].b) * mix_c;
                }

                float r = base_r * lr;
                float g = static_cast<float>(px.g) * lg;
                float b = base_b * lb;

                if (env.desaturate > 0.001f) {
                    const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
                    const float d = std::min(1.0f, env.desaturate);
                    r = r + (luma - r) * d;
                    g = g + (luma - g) * d;
                    b = b + (luma - b) * d;
                }

                if (env.contrast_boost > 0.001f) {
                    const float cb = 1.0f + std::min(1.0f, env.contrast_boost) * 0.65f;
                    r = (r - 127.5f) * cb + 127.5f;
                    g = (g - 127.5f) * cb + 127.5f;
                    b = (b - 127.5f) * cb + 127.5f;
                }

                if (env.vignette_boost > 0.001f) {
                    const float nx = (static_cast<float>(x) + 0.5f) * inv_w - 0.5f;
                    const float vig = std::max(0.0f, 1.0f - env.vignette_boost * 1.4f * (nx * nx + ny * ny));
                    r *= vig;
                    g *= vig;
                    b *= vig;
                }

                if (env.flash_alpha > 0.001f) {
                    const float fa = std::min(1.0f, env.flash_alpha);
                    r = r * (1.0f - fa) + env.flash_r * 255.0f * fa;
                    g = g * (1.0f - fa) + env.flash_g * 255.0f * fa;
                    b = b * (1.0f - fa) + env.flash_b * 255.0f * fa;
                }

                if (fog_w > 0.0001f) {
                    r = r * (1.0f - fog_w) + (fog_rgb.r * 255.0f) * fog_w;
                    g = g * (1.0f - fog_w) + (fog_rgb.g * 255.0f) * fog_w;
                    b = b * (1.0f - fog_w) + (fog_rgb.b * 255.0f) * fog_w;
                }

                if (need_hd2d_contrast) {
                    const float ac = std::max(
                        kHd2dMinAmbientContrast,
                        std::min(kHd2dMaxAmbientContrast, last_perspective_camera_.ambient_contrast));
                    r = (r - 127.5f) * ac + 127.5f;
                    g = (g - 127.5f) * ac + 127.5f;
                    b = (b - 127.5f) * ac + 127.5f;
                }

                surface_.set_pixel(x, y, ClassicRgbaColor{clamp_u8(r), clamp_u8(g), clamp_u8(b), px.a});
            }
        }
    }

    for (std::size_t pi = 0u; pi < particle_count; ++pi) {
        const RenderParticlePayload& pt = particles[pi];
        const int radius = std::max(1, static_cast<int>(std::round(pt.size_px * 0.5f)));
        const int cx = static_cast<int>(std::round(pt.x + cam_x));
        const int cy = static_cast<int>(std::round(pt.y + cam_y));
        const float alpha_f = static_cast<float>(pt.color.a) / 255.0f;

        for (int dy = -radius; dy <= radius; ++dy) {
            const int py = cy + dy;
            if (py < 0 || py >= height_) {
                continue;
            }
            for (int dx = -radius; dx <= radius; ++dx) {
                const int px_coord = cx + dx;
                if (px_coord < 0 || px_coord >= width_) {
                    continue;
                }
                if (pt.additive) {
                    const ClassicRgbaColor dst = surface_.get_pixel(px_coord, py);
                    surface_.set_pixel(px_coord, py, ClassicRgbaColor{
                        clamp_u8(static_cast<float>(dst.r) + static_cast<float>(pt.color.r) * alpha_f),
                        clamp_u8(static_cast<float>(dst.g) + static_cast<float>(pt.color.g) * alpha_f),
                        clamp_u8(static_cast<float>(dst.b) + static_cast<float>(pt.color.b) * alpha_f),
                        dst.a
                    });
                } else {
                    surface_.blend_pixel(px_coord, py, pt.color);
                }
            }
        }
    }
}

bool SoftwareRenderBackend::execute_base_geometry_only(const RenderCommandList& commands) {
    if (surface_.empty()) {
        return false;
    }

    float cam_x = 0.0f;
    float cam_y = 0.0f;
    commands.for_each([&](const RenderCommand& cmd) {
        (void)draw_base_geometry_command(surface_, cmd, cam_x, cam_y);
    });
    post_surface_active_ = false;
    last_perspective_camera_ = RenderPerspectiveCameraSpec{};
    last_hd2d_shadow_count_ = 0u;
    last_sprite_rim_ = RenderSpriteRimSpec{};
    last_dof_bloom_ = RenderDofBloomSpec{};
    last_color_grade_ = RenderColorGradeSpec{};
    last_atmosphere_ = RenderAtmosphereSpec{};
    return true;
}

bool SoftwareRenderBackend::execute_base_geometry_sorted_hd2d(
    const RenderCommandList& commands,
    const RenderPerspectiveCameraSpec& cam,
    RenderBillboardShadowSpec* out_shadows,
    std::size_t max_shadows,
    std::size_t& out_shadow_count,
    bool rasterize_shadows,
    bool rasterize_rim) {
    out_shadow_count = 0u;
    if (surface_.empty()) {
        return false;
    }
    RenderSpriteRimSpec cmd_rim{};
    commands.for_each([&](const RenderCommand& c) {
        if (c.type == RenderCommandType::set_sprite_rim) {
            cmd_rim = sanitize_render_sprite_rim(c.sprite_rim);
        }
    });
    const bool need_sort = cam.pitch_tilt_deg > 0.0001f;
    const bool need_shadows = cam.ground_shadow_strength > 0.0001f;
    if (!need_sort && !need_shadows && !(rasterize_rim && is_sprite_rim_active(cmd_rim))) {
        return execute_base_geometry_only(commands);
    }

    constexpr std::size_t kMaxInlineSprites = 64u;
    std::array<const RenderCommand*, kMaxInlineSprites> inline_sprites{};
    std::size_t inline_count = 0u;
    bool using_overflow = false;

    float cam_x = 0.0f;
    float cam_y = 0.0f;
    commands.for_each([&](const RenderCommand& cmd) {
        if (cmd.type == RenderCommandType::draw_sprite_quad) {
            if (!using_overflow) {
                if (inline_count < kMaxInlineSprites) {
                    inline_sprites[inline_count++] = &cmd;
                } else {
                    hd2d_sprite_scratch_.assign(inline_sprites.begin(), inline_sprites.end());
                    hd2d_sprite_scratch_.push_back(&cmd);
                    using_overflow = true;
                }
            } else {
                hd2d_sprite_scratch_.push_back(&cmd);
            }
            return;
        }
        (void)draw_base_geometry_command(surface_, cmd, cam_x, cam_y);
    });

    const RenderCommand** sprite_ptr =
        using_overflow ? hd2d_sprite_scratch_.data() : inline_sprites.data();
    const std::size_t sprite_count =
        using_overflow ? hd2d_sprite_scratch_.size() : inline_count;

    if (need_sort && sprite_count > 1u) {
        insertion_sort_hd2d_sprites(sprite_ptr, sprite_count);
    }

    std::size_t total_shadows = 0u;
    if (need_shadows) {
        for (std::size_t i = 0u; i < sprite_count; ++i) {
            const RenderBillboardShadowSpec sh = compute_hd2d_billboard_shadow(
                sprite_ptr[i]->sprite_quad,
                sprite_ptr[i]->sort_layer,
                cam,
                cam_x,
                cam_y);
            if (total_shadows < kMaxGpuBillboardShadows) {
                ++total_shadows;
            }
            if (out_shadows != nullptr && out_shadow_count < max_shadows) {
                out_shadows[out_shadow_count++] = sh;
            }
            if (rasterize_shadows) {
                draw_ground_shadow_on_surface(surface_, sh, cam.shadow_softness);
            }
        }
    }

    for (std::size_t i = 0u; i < sprite_count; ++i) {
        (void)draw_base_geometry_command(surface_, *sprite_ptr[i], cam_x, cam_y);
        if (rasterize_rim && is_sprite_rim_active(cmd_rim)) {
            apply_sprite_rim_on_surface(surface_, sprite_ptr[i]->sprite_quad, cam_x, cam_y, cmd_rim);
        }
    }

    post_surface_active_ = false;
    last_perspective_camera_ = cam;
    last_hd2d_shadow_count_ = total_shadows;
    last_sprite_rim_ = cmd_rim;
    last_dof_bloom_ = RenderDofBloomSpec{};
    last_color_grade_ = RenderColorGradeSpec{};
    last_atmosphere_ = RenderAtmosphereSpec{};
    return true;
}

bool SoftwareRenderBackend::execute(const RenderCommandList& commands) {
    if (surface_.empty()) {
        return false;
    }

    EnvironmentLightingState env{};
    float cam_x = 0.0f;
    float cam_y = 0.0f;
    RenderCustomUniformsPayload custom_uniforms{};
    RenderPerspectiveCameraSpec perspective_cam{};
    RenderSpriteRimSpec sprite_rim{};
    RenderDofBloomSpec dof_bloom{};
    RenderColorGradeSpec color_grade{};
    RenderAtmosphereSpec atmosphere{};
    bool has_custom_uniforms = false;
    commands.for_each([&](const RenderCommand& cmd) {
        if (cmd.type == RenderCommandType::set_perspective_camera) {
            perspective_cam = sanitize_render_perspective_camera(cmd.perspective_camera);
        } else if (cmd.type == RenderCommandType::set_sprite_rim) {
            sprite_rim = sanitize_render_sprite_rim(cmd.sprite_rim);
        } else if (cmd.type == RenderCommandType::set_dof_bloom) {
            dof_bloom = sanitize_render_dof_bloom(cmd.dof_bloom);
        } else if (cmd.type == RenderCommandType::set_color_grade) {
            color_grade = sanitize_render_color_grade(cmd.color_grade);
        } else if (cmd.type == RenderCommandType::set_atmosphere) {
            atmosphere = sanitize_render_atmosphere(cmd.atmosphere);
        }
    });
    const bool hd2d_sorted =
        perspective_cam.pitch_tilt_deg > 0.0001f ||
        perspective_cam.ground_shadow_strength > 0.0001f;
    std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> sw_shadows{};
    std::size_t sw_shadow_count = 0u;
    if (hd2d_sorted) {
        (void)execute_base_geometry_sorted_hd2d(
            commands,
            perspective_cam,
            sw_shadows.data(),
            sw_shadows.size(),
            sw_shadow_count,
            true,
            true);
    } else {
        last_hd2d_shadow_count_ = 0u;
    }

    std::vector<RenderPointLightPayload> lights;
    std::vector<RenderSpotLightPayload> spot_lights;
    std::vector<RenderParticlePayload> particles;

    commands.for_each([&](const RenderCommand& cmd) {
        if (!hd2d_sorted && draw_base_geometry_command(surface_, cmd, cam_x, cam_y)) {
            if (cmd.type == RenderCommandType::draw_sprite_quad && is_sprite_rim_active(sprite_rim)) {
                apply_sprite_rim_on_surface(surface_, cmd.sprite_quad, cam_x, cam_y, sprite_rim);
            }
            return;
        }
        switch (cmd.type) {
            case RenderCommandType::set_camera_offset:
                cam_x = cmd.camera_offset.offset_x;
                cam_y = cmd.camera_offset.offset_y;
                break;
            case RenderCommandType::set_environment_lighting:
                env = cmd.lighting;
                break;
            case RenderCommandType::set_custom_uniforms:
                custom_uniforms = cmd.custom_uniforms;
                has_custom_uniforms = true;
                break;
            case RenderCommandType::set_perspective_camera:
            case RenderCommandType::set_sprite_rim:
            case RenderCommandType::set_dof_bloom:
            case RenderCommandType::set_color_grade:
            case RenderCommandType::set_atmosphere:
                break;
            case RenderCommandType::add_point_light:
                if (lights.size() < kMaxGpuPointLights) {
                    lights.push_back(cmd.point_light);
                }
                break;
            case RenderCommandType::add_spot_light:
                if (spot_lights.size() < kMaxGpuSpotLights) {
                    spot_lights.push_back(cmd.spot_light);
                }
                break;
            case RenderCommandType::draw_particle:
                particles.push_back(cmd.particle);
                break;
            default:
                break;
        }
    });
    if (!has_custom_uniforms) {
        custom_uniforms.camera_shake_x = cam_x;
        custom_uniforms.camera_shake_y = cam_y;
    }
    last_custom_uniforms_ = custom_uniforms;
    last_perspective_camera_ = perspective_cam;
    last_sprite_rim_ = sprite_rim;
    last_dof_bloom_ = dof_bloom;
    last_color_grade_ = color_grade;
    last_atmosphere_ = atmosphere;

    apply_lighting_and_particles(
        env,
        lights.empty() ? nullptr : lights.data(),
        lights.size(),
        spot_lights.empty() ? nullptr : spot_lights.data(),
        spot_lights.size(),
        particles.empty() ? nullptr : particles.data(),
        particles.size(),
        cam_x,
        cam_y);
    apply_tilt_shift_dof_on_surface(surface_, fx_scratch_surface_, perspective_cam, dof_bloom);
    apply_soft_threshold_bloom_on_surface(
        surface_, fx_scratch_surface_, shader_preset_.bloom_strength, dof_bloom);
    apply_atmosphere_on_surface(surface_, env, atmosphere);
    apply_color_grade_on_surface(surface_, color_grade);

    ClassicShaderPreset post_preset = shader_preset_;
    post_preset.bloom_strength = 0.0f;
    if (preset_requires_postprocess(post_preset)) {
        const std::vector<std::uint8_t> src_rgba = surface_.to_rgba_bytes(false);
        std::vector<std::uint8_t> dst_rgba = apply_software_postprocess_rgba(
            src_rgba, width_, height_, width_, height_, post_preset);
        post_surface_ = ClassicRgbaSurface::create(width_, height_, format_);
        const std::size_t pixel_count = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
        if (format_ == ClassicPixelFormat::rgba8888) {
            std::memcpy(post_surface_.data(), dst_rgba.data(), pixel_count * 4u);
        } else {
            for (std::size_t i = 0u; i < pixel_count; ++i) {
                std::uint8_t* p = post_surface_.data() + i * 4u;
                p[0] = dst_rgba[i * 4u + 2u];
                p[1] = dst_rgba[i * 4u + 1u];
                p[2] = dst_rgba[i * 4u + 0u];
                p[3] = dst_rgba[i * 4u + 3u];
            }
        }
        post_surface_active_ = true;
    } else {
        post_surface_active_ = false;
    }

    return true;
}

const ClassicRgbaSurface* SoftwareRenderBackend::present_surface() const noexcept {
    if (surface_.empty()) {
        return nullptr;
    }
    return post_surface_active_ ? &post_surface_ : &surface_;
}

} // namespace captain
