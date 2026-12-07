#include "captain/render_backend.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace captain {
namespace {

constexpr unsigned int kGlVersionEnum = 0x1F02u;
constexpr unsigned int kGlVertexShader = 0x8B31u;
constexpr unsigned int kGlFragmentShader = 0x8B30u;
constexpr unsigned int kGlCompileStatus = 0x8B81u;
constexpr unsigned int kGlLinkStatus = 0x8B82u;
constexpr unsigned int kGlArrayBuffer = 0x8892u;
constexpr unsigned int kGlStaticDraw = 0x88E4u;
constexpr unsigned int kGlDynamicDraw = 0x88E8u;
constexpr unsigned int kGlTexture2D = 0x0DE1u;
constexpr unsigned int kGlTexture0 = 0x84C0u;
constexpr unsigned int kGlTextureMinFilter = 0x2801u;
constexpr unsigned int kGlTextureMagFilter = 0x2800u;
constexpr unsigned int kGlTextureWrapS = 0x2802u;
constexpr unsigned int kGlTextureWrapT = 0x2803u;
constexpr unsigned int kGlClampToEdge = 0x812Fu;
constexpr unsigned int kGlNearest = 0x2600u;
constexpr unsigned int kGlRgba = 0x1908u;
constexpr unsigned int kGlRgba8 = 0x8058u;
constexpr unsigned int kGlUnsignedByte = 0x1401u;
constexpr unsigned int kGlFloat = 0x1406u;
constexpr unsigned int kGlBlend = 0x0BE2u;
constexpr unsigned int kGlProgramPointSize = 0x8642u;
constexpr unsigned int kGlSrcAlpha = 0x0302u;
constexpr unsigned int kGlOneMinusSrcAlpha = 0x0303u;
constexpr unsigned int kGlOne = 0x0001u;
constexpr unsigned int kGlTriangles = 0x0004u;
constexpr unsigned int kGlPoints = 0x0000u;
constexpr unsigned int kGlColorBufferBit = 0x00004000u;
constexpr unsigned int kGlFramebuffer = 0x8D40u;
constexpr unsigned int kGlColorAttachment0 = 0x8CE0u;
constexpr unsigned int kGlFramebufferComplete = 0x8CD5u;

bool parse_gl_major_minor(const char* version_str, int& major, int& minor) noexcept {
    if (version_str == nullptr) {
        return false;
    }
    int mj = 0;
    int mn = 0;
    int idx = 0;
    while (version_str[idx] >= '0' && version_str[idx] <= '9') {
        mj = mj * 10 + (version_str[idx] - '0');
        ++idx;
    }
    if (version_str[idx] != '.') {
        return false;
    }
    ++idx;
    if (version_str[idx] < '0' || version_str[idx] > '9') {
        return false;
    }
    while (version_str[idx] >= '0' && version_str[idx] <= '9') {
        mn = mn * 10 + (version_str[idx] - '0');
        ++idx;
    }
    major = mj;
    minor = mn;
    return true;
}

bool is_glsl_ident_char(char ch) noexcept {
    return (ch >= 'a' && ch <= 'z') ||
           (ch >= 'A' && ch <= 'Z') ||
           (ch >= '0' && ch <= '9') ||
           ch == '_';
}

bool contains_glsl_token(std::string_view src, std::string_view token) noexcept {
    std::size_t pos = 0u;
    while ((pos = src.find(token, pos)) != std::string_view::npos) {
        const bool left_ok = (pos == 0u) || !is_glsl_ident_char(src[pos - 1u]);
        const std::size_t end = pos + token.size();
        const bool right_ok = (end >= src.size()) || !is_glsl_ident_char(src[end]);
        if (left_ok && right_ok) {
            return true;
        }
        pos = end;
    }
    return false;
}

std::string strip_glsl_comments(std::string_view src) {
    std::string out;
    out.reserve(src.size());
    bool in_line = false;
    bool in_block = false;
    for (std::size_t i = 0u; i < src.size(); ++i) {
        const char c = src[i];
        const char next = (i + 1u < src.size()) ? src[i + 1u] : '\0';
        if (in_line) {
            if (c == '\n') {
                in_line = false;
                out.push_back('\n');
            }
            continue;
        }
        if (in_block) {
            if (c == '*' && next == '/') {
                in_block = false;
                ++i;
            } else if (c == '\n') {
                out.push_back('\n');
            }
            continue;
        }
        if (c == '/' && next == '/') {
            in_line = true;
            ++i;
            continue;
        }
        if (c == '/' && next == '*') {
            in_block = true;
            ++i;
            continue;
        }
        out.push_back(c);
    }
    return out;
}

} // namespace

bool Gl33FunctionTable::is_complete() const noexcept {
    return glGetString != nullptr &&
           glCreateShader != nullptr &&
           glShaderSource != nullptr &&
           glCompileShader != nullptr &&
           glGetShaderiv != nullptr &&
           glDeleteShader != nullptr &&
           glCreateProgram != nullptr &&
           glAttachShader != nullptr &&
           glLinkProgram != nullptr &&
           glGetProgramiv != nullptr &&
           glUseProgram != nullptr &&
           glDeleteProgram != nullptr &&
           glGetUniformLocation != nullptr &&
           glUniform1i != nullptr &&
           glUniform1f != nullptr &&
           glUniform2f != nullptr &&
           glUniform3f != nullptr &&
           glUniform4f != nullptr &&
           glGenVertexArrays != nullptr &&
           glBindVertexArray != nullptr &&
           glDeleteVertexArrays != nullptr &&
           glGenBuffers != nullptr &&
           glBindBuffer != nullptr &&
           glBufferData != nullptr &&
           glDeleteBuffers != nullptr &&
           glGenTextures != nullptr &&
           glBindTexture != nullptr &&
           glTexParameteri != nullptr &&
           glTexImage2D != nullptr &&
           glTexSubImage2D != nullptr &&
           glDeleteTextures != nullptr &&
           glEnable != nullptr &&
           glDisable != nullptr &&
           glBlendFunc != nullptr &&
           glViewport != nullptr &&
           glClearColor != nullptr &&
           glClear != nullptr &&
           glDrawArrays != nullptr &&
           glEnableVertexAttribArray != nullptr &&
           glVertexAttribPointer != nullptr &&
           glActiveTexture != nullptr &&
           glGenFramebuffers != nullptr &&
           glBindFramebuffer != nullptr &&
           glFramebufferTexture2D != nullptr &&
           glDeleteFramebuffers != nullptr &&
           glCheckFramebufferStatus != nullptr &&
           glReadPixels != nullptr &&
           glGetError != nullptr;
}

std::string emit_glsl_330_lighting_vertex_shader() {
    return
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "layout(location = 1) in vec2 aTexCoord;\n"
        "out vec2 vTexCoord;\n"
        "void main() {\n"
        "    vTexCoord = aTexCoord;\n"
        "    gl_Position = vec4(aPosition, 0.0, 1.0);\n"
        "}\n";
}

std::string emit_glsl_330_lighting_fragment_shader() {
    return
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uSceneTex;\n"
        "uniform vec2 uCanvasSize;\n"
        "uniform vec4 uAmbient;\n"
        "uniform vec4 uFlash;\n"
        "uniform float uVignetteBoost;\n"
        "uniform float uDesaturate;\n"
        "uniform float uChromaticPulse;\n"
        "uniform float uContrastBoost;\n"
        "uniform int uLightCount;\n"
        "uniform vec4 uLightPosRadius[16];\n"
        "uniform vec4 uLightColorIntensity[16];\n"
        "uniform int uSpotLightCount;\n"
        "uniform vec4 uSpotLightPosRange[8];\n"
        "uniform vec4 uSpotLightDirCos[8];\n"
        "uniform vec4 uSpotLightColorIntensity[8];\n"
        "void main() {\n"
        "    vec4 base = texture(uSceneTex, vTexCoord);\n"
        "    if (uChromaticPulse > 0.001) {\n"
        "        float cp = clamp(uChromaticPulse, 0.0, 1.0);\n"
        "        vec2 cdir = vTexCoord - vec2(0.5);\n"
        "        float edge = clamp(length(cdir) * 2.0, 0.0, 1.0);\n"
        "        vec2 off = cdir * (cp * 0.018 * (0.25 + 0.75 * edge));\n"
        "        float rCh = texture(uSceneTex, clamp(vTexCoord + off, vec2(0.0), vec2(1.0))).r;\n"
        "        float bCh = texture(uSceneTex, clamp(vTexCoord - off, vec2(0.0), vec2(1.0))).b;\n"
        "        float blendC = cp * (0.35 + 0.65 * edge);\n"
        "        base.r = mix(base.r, rCh, blendC);\n"
        "        base.b = mix(base.b, bCh, blendC);\n"
        "    }\n"
        "    vec2 pixelPos = vec2(vTexCoord.x * uCanvasSize.x, (1.0 - vTexCoord.y) * uCanvasSize.y);\n"
        "    vec3 lightAccum = uAmbient.rgb * uAmbient.a;\n"
        "    for (int i = 0; i < uLightCount && i < 16; ++i) {\n"
        "        vec2 delta = pixelPos - uLightPosRadius[i].xy;\n"
        "        float radius = max(uLightPosRadius[i].z, 0.001);\n"
        "        float dist = length(delta);\n"
        "        if (dist < radius) {\n"
        "            float falloff = 1.0 - (dist / radius);\n"
        "            lightAccum += uLightColorIntensity[i].rgb * (falloff * falloff * uLightColorIntensity[i].a);\n"
        "        }\n"
        "    }\n"
        "    for (int j = 0; j < uSpotLightCount && j < 8; ++j) {\n"
        "        vec2 delta = pixelPos - uSpotLightPosRange[j].xy;\n"
        "        float range = max(uSpotLightPosRange[j].z, 0.001);\n"
        "        float dist = length(delta);\n"
        "        if (dist < range) {\n"
        "            float radial = 1.0 - (dist / range);\n"
        "            float cone = 1.0;\n"
        "            if (dist > 0.001) {\n"
        "                float cosTheta = dot(delta / dist, uSpotLightDirCos[j].xy);\n"
        "                cone = smoothstep(uSpotLightPosRange[j].w, uSpotLightDirCos[j].z, cosTheta);\n"
        "            }\n"
        "            lightAccum += uSpotLightColorIntensity[j].rgb * (radial * radial * cone * uSpotLightColorIntensity[j].a);\n"
        "        }\n"
        "    }\n"
        "    vec3 col = base.rgb * lightAccum;\n"
        "    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n"
        "    col = mix(col, vec3(luma), clamp(uDesaturate, 0.0, 1.0));\n"
        "    if (uContrastBoost > 0.001) {\n"
        "        float cb = 1.0 + clamp(uContrastBoost, 0.0, 1.0) * 0.65;\n"
        "        col = clamp((col - 0.5) * cb + 0.5, 0.0, 1.0);\n"
        "    }\n"
        "    vec2 d = vTexCoord - vec2(0.5);\n"
        "    col *= clamp(1.0 - uVignetteBoost * 1.4 * dot(d, d), 0.0, 1.0);\n"
        "    col = mix(col, uFlash.rgb, clamp(uFlash.a, 0.0, 1.0));\n"
        "    FragColor = vec4(clamp(col, 0.0, 1.0), base.a);\n"
        "}\n";
}

std::string emit_glsl_330_particle_vertex_shader() {
    return
        "#version 330 core\n"
        "layout(location = 0) in vec2 aPosition;\n"
        "uniform vec2 uCanvasSize;\n"
        "uniform float uPointSize;\n"
        "void main() {\n"
        "    vec2 ndc = (aPosition / max(uCanvasSize, vec2(1.0))) * 2.0 - 1.0;\n"
        "    ndc.y = -ndc.y;\n"
        "    gl_Position = vec4(ndc, 0.0, 1.0);\n"
        "    gl_PointSize = max(1.0, uPointSize);\n"
        "}\n";
}

std::string emit_glsl_330_particle_fragment_shader() {
    return
        "#version 330 core\n"
        "out vec4 FragColor;\n"
        "uniform vec4 uParticleColor;\n"
        "void main() {\n"
        "    FragColor = uParticleColor;\n"
        "}\n";
}

std::string emit_hd2d_ground_shadow_shader_chunk() {
    return
        "uniform int uHd2dShadowCount = 0;\n"
        "uniform vec4 uHd2dShadows[24];\n"
        "uniform float uHd2dShadowOpacities[24];\n\n"
        "float evalHd2dGroundShadowOcclusion(vec2 uv) {\n"
        "    if (uHd2dGroundShadowStrength <= 0.0001 || uHd2dShadowCount <= 0) {\n"
        "        return 0.0;\n"
        "    }\n"
        "    float occ = 0.0;\n"
        "    for (int i = 0; i < uHd2dShadowCount && i < 24; ++i) {\n"
        "        vec2 rad = max(uHd2dShadows[i].zw, vec2(0.002));\n"
        "        vec2 delta = (uv - uHd2dShadows[i].xy) / rad;\n"
        "        delta.x -= delta.y * 0.22;\n"
        "        float d2 = dot(delta, delta);\n"
        "        float soft = clamp(uHd2dShadowSoftness, 0.0, 1.0);\n"
        "        float d2Limit = 1.0 + soft * 1.25;\n"
        "        if (d2 < d2Limit) {\n"
        "            float hardW = max(0.0, 1.0 - d2);\n"
        "            float softT = clamp(1.0 - d2 / d2Limit, 0.0, 1.0);\n"
        "            float softW = softT * softT * (3.0 - 2.0 * softT) * (1.0 - 0.15 * soft);\n"
        "            float w = mix(hardW, softW, soft) * clamp(uHd2dShadowOpacities[i], 0.0, 0.85);\n"
        "            occ = max(occ, w);\n"
        "        }\n"
        "    }\n"
        "    return clamp(occ, 0.0, 0.75);\n"
        "}\n\n";
}

std::string emit_hd2d_sprite_rim_shader_chunk() {
    return
        "uniform float uHd2dRimIntensity = 0.0;\n"
        "uniform float uHd2dRimThicknessPx = 1.5;\n"
        "uniform vec3 uHd2dRimColor = vec3(1.0, 0.92, 0.72);\n"
        "uniform vec2 uHd2dRimDir = vec2(0.7071, -0.7071);\n"
        "uniform int uHd2dRimSpriteCount = 0;\n"
        "uniform vec4 uHd2dRimSprites[24];\n\n"
        "vec3 evalHd2dSpriteRimLight(vec2 uv) {\n"
        "    if (uHd2dRimIntensity <= 0.0001 || uHd2dRimSpriteCount <= 0) {\n"
        "        return vec3(0.0);\n"
        "    }\n"
        "    vec2 pxPos = uv * max(uSourceSize, vec2(1.0));\n"
        "    float tpx = clamp(uHd2dRimThicknessPx, 0.5, 4.0);\n"
        "    float bestW = 0.0;\n"
        "    for (int i = 0; i < uHd2dRimSpriteCount && i < 24; ++i) {\n"
        "        vec2 ctr = uHd2dRimSprites[i].xy * uSourceSize;\n"
        "        vec2 halfSz = max(uHd2dRimSprites[i].zw * uSourceSize, vec2(1.0));\n"
        "        vec2 d = abs(pxPos - ctr) - halfSz;\n"
        "        if (d.x <= 0.0 && d.y <= 0.0) {\n"
        "            float distX = halfSz.x - abs(pxPos.x - ctr.x);\n"
        "            float distY = halfSz.y - abs(pxPos.y - ctr.y);\n"
        "            float minD = min(distX, distY);\n"
        "            if (minD < tpx) {\n"
        "                vec2 n = (distX <= distY)\n"
        "                    ? vec2(pxPos.x >= ctr.x ? 1.0 : -1.0, 0.0)\n"
        "                    : vec2(0.0, pxPos.y >= ctr.y ? 1.0 : -1.0);\n"
        "                float facing = max(0.0, dot(n, uHd2dRimDir));\n"
        "                float edgeF = clamp((tpx - minD) / tpx, 0.0, 1.0);\n"
        "                bestW = max(bestW, facing * edgeF * clamp(uHd2dRimIntensity, 0.0, 1.0));\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    return clamp(uHd2dRimColor, 0.0, 1.0) * (bestW * 0.75);\n"
        "}\n\n";
}

std::string emit_hd2d_postprocess_fragment_shader(const ClassicShaderPreset& preset) {
    std::string src = emit_glsl_330_fragment_shader(preset);
    const std::string_view main_hdr = "void main() {\n";
    const std::string_view src_coord_line = "    vec2 srcCoord = uv * uSourceSize;\n";
    const std::string_view col_base_line = "    vec3 col = base.rgb;\n";

    const std::size_t pos_main = src.find(main_hdr);
    if (pos_main != std::string::npos) {
        src.insert(
            pos_main,
            "uniform float uHd2dPitchTiltDeg = 0.0;\n"
            "uniform float uHd2dFovDeg = 45.0;\n"
            "uniform float uHd2dCameraHeight = 180.0;\n"
            "uniform float uHd2dDofFocalDistance = 180.0;\n"
            "uniform float uHd2dDofStrength = 0.0;\n"
            "uniform float uHd2dHorizonFogDensity = 0.0;\n"
            "uniform vec3 uHd2dHorizonFogColor = vec3(0.76, 0.84, 0.94);\n"
            "uniform float uHd2dGroundShadowStrength = 0.0;\n"
            "uniform float uHd2dShadowSoftness = 0.0;\n"
            "uniform float uHd2dAmbientContrast = 1.0;\n"
            "uniform float uHd2dFocalY = 0.50;\n"
            "uniform float uHd2dFocalBand = 1.00;\n"
            "uniform float uHd2dBloomThreshold = 0.78;\n"
            "uniform float uHd2dBloomKnee = 0.15;\n"
            "uniform float uHd2dGradeVignette = 0.0;\n"
            "uniform vec3 uHd2dShadowTint = vec3(1.0, 1.0, 1.0);\n"
            "uniform float uHd2dGradeSaturation = 1.0;\n"
            "uniform float uHd2dGradeContrast = 1.0;\n"
            "uniform float uHd2dAtmosSkyMix = 0.0;\n"
            "uniform float uHd2dAtmosSunShaft = 0.0;\n"
            "uniform float uHd2dAtmosSunAzimuthDeg = 45.0;\n"
            "uniform float uHd2dAtmosWeatherSheen = 0.0;\n\n"
            "vec3 evalSoftBloomTap(vec3 c, float thresh, float knee) {\n"
            "    float br = max(c.r, max(c.g, c.b));\n"
            "    float soft = clamp(br - thresh + knee, 0.0, 2.0 * knee);\n"
            "    soft = (knee > 0.0001) ? ((soft * soft) / (4.0 * knee)) : 0.0;\n"
            "    float contrib = max(soft, br - thresh);\n"
            "    float w = clamp(contrib / max(br, 0.0001), 0.0, 1.0);\n"
            "    return c * w;\n"
            "}\n\n" +
                emit_hd2d_ground_shadow_shader_chunk() +
                emit_hd2d_sprite_rim_shader_chunk());
    }
    const std::size_t pos_sc = src.find(src_coord_line);
    if (pos_sc != std::string::npos) {
        src.insert(
            pos_sc,
            "    float hd2dBlurRadius = 0.0;\n"
            "    float hd2dFocalDiff = 0.0;\n"
            "    if (uHd2dPitchTiltDeg > 0.0001) {\n"
            "        float tilt = clamp(uHd2dPitchTiltDeg / 45.0, 0.0, 1.0);\n"
            "        float fovScale = clamp(uHd2dFovDeg / 45.0, 0.4, 1.7);\n"
            "        float hScale = clamp(180.0 / max(uHd2dCameraHeight, 60.0), 0.45, 3.0);\n"
            "        float persp = mix(1.0 - 0.18 * tilt * fovScale, 1.0 + 0.38 * tilt * fovScale * hScale, uv.y);\n"
            "        uv.x = 0.5 + (uv.x - 0.5) * persp;\n"
            "        uv.y = mix(uv.y, pow(clamp(uv.y, 0.0, 1.0), 1.0 + 0.30 * tilt), 0.65 * tilt);\n"
            "        if (uv.x < 0.0 || uv.x >= 1.0 || uv.y < 0.0 || uv.y >= 1.0) {\n"
            "            FragColor = vec4(0.0, 0.0, 0.0, 1.0);\n"
            "            return;\n"
            "        }\n"
            "    }\n"
            "    if (uHd2dDofStrength > 0.0001) {\n"
            "        bool useCustomFocal = abs(uHd2dFocalY - 0.50) > 0.0001 || abs(uHd2dDofFocalDistance - 180.0) <= 0.0001;\n"
            "        float focalY = useCustomFocal\n"
            "            ? clamp(uHd2dFocalY, 0.15, 0.85)\n"
            "            : clamp((uHd2dDofFocalDistance - 50.0) / 450.0, 0.0, 1.0);\n"
            "        float halfBand = clamp(uHd2dFocalBand, 0.10, 1.00) * 0.22;\n"
            "        hd2dFocalDiff = max(0.0, abs(uv.y - focalY) - halfBand);\n"
            "        hd2dBlurRadius = clamp(hd2dFocalDiff * 2.2, 0.0, 1.0) * clamp(uHd2dDofStrength, 0.0, 1.0) * 3.0;\n"
            "    }\n");
    }
    const std::string_view bloom_block =
        "    if (uBloomStrength > 0.0) {\n"
        "        vec2 texel = 1.0 / max(uSourceSize, vec2(1.0));\n"
        "        vec3 halo = 0.25 * (\n"
        "            texture(uTexture, clamp(crispUv + vec2(texel.x, 0.0), 0.0, 1.0)).rgb +\n"
        "            texture(uTexture, clamp(crispUv - vec2(texel.x, 0.0), 0.0, 1.0)).rgb +\n"
        "            texture(uTexture, clamp(crispUv + vec2(0.0, texel.y), 0.0, 1.0)).rgb +\n"
        "            texture(uTexture, clamp(crispUv - vec2(0.0, texel.y), 0.0, 1.0)).rgb);\n"
        "        col += halo * (uBloomStrength * 0.35);\n"
        "    }\n";
    const std::size_t pos_bloom = src.find(bloom_block);
    if (pos_bloom != std::string::npos) {
        src.replace(
            pos_bloom,
            bloom_block.size(),
            "    bool hd2dBloomCustom = abs(uHd2dBloomThreshold - 0.78) > 0.0001 || abs(uHd2dBloomKnee - 0.15) > 0.0001;\n"
            "    float effBloom = (uBloomStrength > 0.0) ? uBloomStrength : (hd2dBloomCustom ? 0.45 : 0.0);\n"
            "    if (effBloom > 0.0) {\n"
            "        vec2 texel = 1.0 / max(uSourceSize, vec2(1.0));\n"
            "        float bThresh = clamp(uHd2dBloomThreshold, 0.35, 1.00);\n"
            "        float bKnee = clamp(uHd2dBloomKnee, 0.00, 0.50);\n"
            "        vec3 b0 = evalSoftBloomTap(texture(uTexture, clamp(crispUv + vec2(texel.x, 0.0), 0.0, 1.0)).rgb, bThresh, bKnee);\n"
            "        vec3 b1 = evalSoftBloomTap(texture(uTexture, clamp(crispUv - vec2(texel.x, 0.0), 0.0, 1.0)).rgb, bThresh, bKnee);\n"
            "        vec3 b2 = evalSoftBloomTap(texture(uTexture, clamp(crispUv + vec2(0.0, texel.y), 0.0, 1.0)).rgb, bThresh, bKnee);\n"
            "        vec3 b3 = evalSoftBloomTap(texture(uTexture, clamp(crispUv - vec2(0.0, texel.y), 0.0, 1.0)).rgb, bThresh, bKnee);\n"
            "        vec3 halo = 0.25 * (b0 + b1 + b2 + b3);\n"
            "        col = clamp(col + halo * (effBloom * 0.35), 0.0, 1.0);\n"
            "    }\n"
            "    if (uHd2dAtmosSkyMix > 0.0001) {\n"
            "        float skyBand = smoothstep(0.42, 1.0, uv.y);\n"
            "        vec3 skyCol = clamp(uHd2dHorizonFogColor * vec3(0.92, 0.98, 1.08), 0.0, 1.0);\n"
            "        col = mix(col, skyCol, clamp(uHd2dAtmosSkyMix, 0.0, 1.0) * 0.62 * skyBand);\n"
            "    }\n"
            "    if (uHd2dAtmosSunShaft > 0.0001) {\n"
            "        float azRad = radians(uHd2dAtmosSunAzimuthDeg);\n"
            "        vec2 shaftOrigin = vec2(0.5 + 0.42 * cos(azRad), 0.96);\n"
            "        vec2 toPx = uv - shaftOrigin;\n"
            "        vec2 beamDir = normalize(vec2(-cos(azRad) * 0.65, -0.76));\n"
            "        float along = clamp(dot(toPx, beamDir), 0.0, 1.25);\n"
            "        float perp = abs(toPx.x * (-beamDir.y) + toPx.y * beamDir.x);\n"
            "        float bw = 0.10 + 0.28 * along;\n"
            "        float beamCore = exp(-(perp * perp) / max(bw * bw * 0.5, 0.001));\n"
            "        float rays = 0.72 + 0.28 * sin((uv.x * beamDir.y - uv.y * beamDir.x) * 34.0 + uHd2dAtmosSunAzimuthDeg * 0.05);\n"
            "        float shaftFalloff = smoothstep(1.25, 0.05, along) * smoothstep(0.05, 0.65, uv.y);\n"
            "        float shaftMask = clamp(beamCore * rays * shaftFalloff * uHd2dAtmosSunShaft * 0.42, 0.0, 0.55);\n"
            "        vec3 shaftColor = clamp(uHd2dHorizonFogColor * 0.65 + vec3(0.35, 0.34, 0.28), 0.0, 1.0);\n"
            "        col = clamp(col + shaftColor * shaftMask, 0.0, 1.0);\n"
            "    }\n"
            "    if (uHd2dAtmosWeatherSheen > 0.0001) {\n"
            "        float azR2 = radians(uHd2dAtmosSunAzimuthDeg);\n"
            "        vec2 sheenCenter = vec2(0.5 + 0.18 * cos(azR2), 0.34);\n"
            "        vec2 sd = (uv - sheenCenter) * vec2(1.0, 1.8);\n"
            "        float sheenZone = exp(-dot(sd, sd) * 5.2) * smoothstep(0.75, 0.12, uv.y);\n"
            "        float turfLuma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n"
            "        float sheenLift = clamp(sheenZone * (0.25 + 0.75 * turfLuma) * uHd2dAtmosWeatherSheen * 0.36, 0.0, 0.45);\n"
            "        col = clamp(col + vec3(0.78, 0.90, 1.00) * sheenLift, 0.0, 1.0);\n"
            "    }\n"
            "    if (any(greaterThan(abs(uHd2dShadowTint - vec3(1.0)), vec3(0.0001)))) {\n"
            "        float gradeLuma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n"
            "        float shadowW = smoothstep(0.72, 0.05, gradeLuma);\n"
            "        col = mix(col, col * clamp(uHd2dShadowTint, 0.0, 1.0), shadowW * 0.72);\n"
            "    }\n"
            "    if (abs(uHd2dGradeSaturation - 1.0) > 0.0001) {\n"
            "        float sat = clamp(uHd2dGradeSaturation, 0.0, 2.0);\n"
            "        float satLuma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n"
            "        float curChroma = max(col.r, max(col.g, col.b)) - min(col.r, min(col.g, col.b));\n"
            "        float satGain = (sat >= 1.0) ? (1.0 + (sat - 1.0) * (1.0 - 0.35 * curChroma)) : sat;\n"
            "        col = clamp(vec3(satLuma) + (col - vec3(satLuma)) * satGain, 0.0, 1.0);\n"
            "    }\n"
            "    if (abs(uHd2dGradeContrast - 1.0) > 0.0001) {\n"
            "        float ct = clamp(uHd2dGradeContrast, 0.5, 1.5);\n"
            "        col = clamp((col - vec3(0.5)) * ct + vec3(0.5), 0.0, 1.0);\n"
            "    }\n"
            "    if (uHd2dGradeVignette > 0.0001) {\n"
            "        float vig = clamp(uHd2dGradeVignette, 0.0, 0.75);\n"
            "        vec2 vd = uv - vec2(0.5);\n"
            "        float r2 = clamp(dot(vd, vd) * 2.0, 0.0, 1.0);\n"
            "        col *= clamp(1.0 - vig * smoothstep(0.18, 1.0, r2), 0.0, 1.0);\n"
            "    }\n");
    }
    const std::size_t pos_col = src.find(col_base_line);
    if (pos_col != std::string::npos) {
        src.insert(
            pos_col + col_base_line.size(),
            "    if (hd2dBlurRadius > 0.05) {\n"
            "        vec2 dofTexel = (1.0 / max(uSourceSize, vec2(1.0))) * hd2dBlurRadius;\n"
            "        vec3 dofTap = 0.20 * (\n"
            "            base.rgb +\n"
            "            texture(uTexture, clamp(crispUv + vec2(dofTexel.x, 0.0), 0.0, 1.0)).rgb +\n"
            "            texture(uTexture, clamp(crispUv - vec2(dofTexel.x, 0.0), 0.0, 1.0)).rgb +\n"
            "            texture(uTexture, clamp(crispUv + vec2(0.0, dofTexel.y), 0.0, 1.0)).rgb +\n"
            "            texture(uTexture, clamp(crispUv - vec2(0.0, dofTexel.y), 0.0, 1.0)).rgb);\n"
            "        float dofBlend = clamp(uHd2dDofStrength * smoothstep(0.03, 0.45, hd2dFocalDiff), 0.0, 1.0);\n"
            "        col = mix(col, dofTap, dofBlend);\n"
            "    }\n"
            "    if (uHd2dGroundShadowStrength > 0.0001) {\n"
            "        float shadowBand = smoothstep(0.0, 0.65, 1.0 - uv.y);\n"
            "        float shadowFactor = 1.0 - clamp(uHd2dGroundShadowStrength, 0.0, 1.0) * 0.28 * shadowBand;\n"
            "        float contactOcc = evalHd2dGroundShadowOcclusion(uv);\n"
            "        col *= shadowFactor * (1.0 - contactOcc);\n"
            "    }\n"
            "    if (uHd2dRimIntensity > 0.0001) {\n"
            "        col = clamp(col + evalHd2dSpriteRimLight(uv), 0.0, 1.0);\n"
            "    }\n"
            "    if (uHd2dHorizonFogDensity > 0.0001) {\n"
            "        float fogWeight = smoothstep(0.25, 1.0, uv.y) * clamp(uHd2dHorizonFogDensity, 0.0, 1.0) * 0.55;\n"
            "        col = mix(col, clamp(uHd2dHorizonFogColor, 0.0, 1.0), fogWeight);\n"
            "    }\n"
            "    if (abs(uHd2dAmbientContrast - 1.0) > 0.0001) {\n"
            "        float ac = clamp(uHd2dAmbientContrast, 0.5, 1.5);\n"
            "        col = clamp((col - vec3(0.5)) * ac + vec3(0.5), 0.0, 1.0);\n"
            "    }\n");
    }
    return src;
}

bool validate_sandboxed_glsl_330_fragment_shader(
    std::string_view source,
    std::string& out_error) {
    if (source.empty()) {
        out_error = "Custom GLSL shader source is empty";
        return false;
    }
    if (source.size() > kMaxCustomGlslBytes) {
        out_error = "Custom GLSL shader exceeds 64 KiB sandbox size limit";
        return false;
    }
    std::size_t line_count = 1u;
    for (const char ch : source) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (ch == '\n') {
            ++line_count;
            if (line_count > 1024u) {
                out_error = "Custom GLSL shader exceeds 1024-line sandbox limit";
                return false;
            }
        }
        if ((u < 0x20u && ch != '\n' && ch != '\r' && ch != '\t') || u == 0x7Fu) {
            out_error = "Custom GLSL shader contains disallowed control bytes";
            return false;
        }
    }

    const std::string stripped = strip_glsl_comments(source);
    const std::size_t first_non_ws = stripped.find_first_not_of(" \t\r\n");
    if (first_non_ws == std::string::npos) {
        out_error = "Custom GLSL shader contains no code";
        return false;
    }
    if (stripped.compare(first_non_ws, 17u, "#version 330 core") != 0) {
        out_error = "Custom GLSL shader must begin with '#version 330 core'";
        return false;
    }
    const std::size_t after_ver = first_non_ws + 17u;
    if (after_ver < stripped.size() &&
        stripped[after_ver] != '\n' &&
        stripped[after_ver] != '\r' &&
        stripped[after_ver] != ' ' &&
        stripped[after_ver] != '\t') {
        out_error = "Custom GLSL shader '#version 330 core' directive must end cleanly at whitespace/newline";
        return false;
    }
    if (stripped.find("#version", after_ver) != std::string::npos) {
        out_error = "Duplicate '#version' directive disallowed in sandboxed GLSL";
        return false;
    }
    {
        std::size_t line_start = after_ver;
        while (line_start < stripped.size()) {
            std::size_t line_end = stripped.find('\n', line_start);
            if (line_end == std::string::npos) {
                line_end = stripped.size();
            }
            const std::string_view line = std::string_view(stripped).substr(line_start, line_end - line_start);
            const std::size_t ls = line.find_first_not_of(" \t\r");
            if (ls != std::string_view::npos && line[ls] == '#') {
                std::size_t kw = line.find_first_not_of(" \t", ls + 1u);
                if (kw != std::string_view::npos) {
                    std::size_t ke = kw;
                    while (ke < line.size() && is_glsl_ident_char(line[ke])) {
                        ++ke;
                    }
                    const std::string_view dir_kw = line.substr(kw, ke - kw);
                    if (dir_kw == "include" || dir_kw == "extension" ||
                        dir_kw == "pragma" || dir_kw == "line" ||
                        dir_kw == "version" || dir_kw == "undef") {
                        out_error = std::string("Forbidden GLSL preprocessor directive: #") + std::string(dir_kw);
                        return false;
                    }
                }
            }
            line_start = (line_end < stripped.size()) ? (line_end + 1u) : stripped.size();
        }
    }
    if (stripped.find("void main") == std::string::npos) {
        out_error = "Custom GLSL shader must define 'void main()'";
        return false;
    }
    if (stripped.find("FragColor") == std::string::npos &&
        stripped.find("out vec4") == std::string::npos) {
        out_error = "Custom GLSL shader must declare/write fragment color output";
        return false;
    }

    static constexpr const char* kForbiddenDirectives[] = {
        "#include", "#extension", "#pragma", "#line"
    };
    for (const char* dir : kForbiddenDirectives) {
        if (stripped.find(dir) != std::string::npos) {
            out_error = std::string("Forbidden GLSL preprocessor directive: ") + dir;
            return false;
        }
    }

    if (stripped.find("__") != std::string::npos) {
        out_error = "Reserved '__' identifier disallowed in sandboxed GLSL";
        return false;
    }

    static constexpr const char* kForbiddenTokens[] = {
        "image1D", "image2D", "image3D", "uimage2D", "iimage2D",
        "imageStore", "imageLoad", "imageAtomicAdd", "imageAtomicExchange",
        "atomicCounter", "atomicAdd", "shared", "buffer", "local_size_x",
        "local_size_y", "local_size_z", "subroutine", "gl_FragDepth", "asm",
        "while", "do"
    };
    for (const char* tok : kForbiddenTokens) {
        if (contains_glsl_token(stripped, tok)) {
            out_error = std::string("Forbidden GLSL sandbox construct: ") + tok;
            return false;
        }
    }

    out_error.clear();
    return true;
}

bool probe_current_gl33_table(Gl33FunctionTable& out_table, std::string& out_diagnostic) {
#ifdef _WIN32
    HMODULE opengl_dll = GetModuleHandleA("opengl32.dll");
    if (opengl_dll == nullptr) {
        opengl_dll = LoadLibraryA("opengl32.dll");
    }
    if (opengl_dll == nullptr) {
        out_diagnostic = "opengl32.dll unavailable; falling back to software renderer";
        return false;
    }

    using WglGetCurrentContextFn = void* (WINAPI*)(void);
    using WglGetProcAddressFn = void* (WINAPI*)(const char*);
    auto wgl_get_ctx = reinterpret_cast<WglGetCurrentContextFn>(
        reinterpret_cast<void*>(GetProcAddress(opengl_dll, "wglGetCurrentContext")));
    auto wgl_get_proc = reinterpret_cast<WglGetProcAddressFn>(
        reinterpret_cast<void*>(GetProcAddress(opengl_dll, "wglGetProcAddress")));

    if (wgl_get_ctx == nullptr || wgl_get_proc == nullptr || wgl_get_ctx() == nullptr) {
        out_diagnostic = "No active OpenGL 3.3 Core context; falling back to software renderer";
        return false;
    }

    auto resolve_proc = [&](const char* name) -> void* {
        void* fn = wgl_get_proc(name);
        if (fn == nullptr) {
            fn = reinterpret_cast<void*>(GetProcAddress(opengl_dll, name));
        }
        return fn;
    };

    Gl33FunctionTable tbl{};
    tbl.glGetString = reinterpret_cast<decltype(tbl.glGetString)>(resolve_proc("glGetString"));
    tbl.glCreateShader = reinterpret_cast<decltype(tbl.glCreateShader)>(resolve_proc("glCreateShader"));
    tbl.glShaderSource = reinterpret_cast<decltype(tbl.glShaderSource)>(resolve_proc("glShaderSource"));
    tbl.glCompileShader = reinterpret_cast<decltype(tbl.glCompileShader)>(resolve_proc("glCompileShader"));
    tbl.glGetShaderiv = reinterpret_cast<decltype(tbl.glGetShaderiv)>(resolve_proc("glGetShaderiv"));
    tbl.glDeleteShader = reinterpret_cast<decltype(tbl.glDeleteShader)>(resolve_proc("glDeleteShader"));
    tbl.glCreateProgram = reinterpret_cast<decltype(tbl.glCreateProgram)>(resolve_proc("glCreateProgram"));
    tbl.glAttachShader = reinterpret_cast<decltype(tbl.glAttachShader)>(resolve_proc("glAttachShader"));
    tbl.glLinkProgram = reinterpret_cast<decltype(tbl.glLinkProgram)>(resolve_proc("glLinkProgram"));
    tbl.glGetProgramiv = reinterpret_cast<decltype(tbl.glGetProgramiv)>(resolve_proc("glGetProgramiv"));
    tbl.glUseProgram = reinterpret_cast<decltype(tbl.glUseProgram)>(resolve_proc("glUseProgram"));
    tbl.glDeleteProgram = reinterpret_cast<decltype(tbl.glDeleteProgram)>(resolve_proc("glDeleteProgram"));
    tbl.glGetUniformLocation = reinterpret_cast<decltype(tbl.glGetUniformLocation)>(resolve_proc("glGetUniformLocation"));
    tbl.glUniform1i = reinterpret_cast<decltype(tbl.glUniform1i)>(resolve_proc("glUniform1i"));
    tbl.glUniform1f = reinterpret_cast<decltype(tbl.glUniform1f)>(resolve_proc("glUniform1f"));
    tbl.glUniform2f = reinterpret_cast<decltype(tbl.glUniform2f)>(resolve_proc("glUniform2f"));
    tbl.glUniform3f = reinterpret_cast<decltype(tbl.glUniform3f)>(resolve_proc("glUniform3f"));
    tbl.glUniform4f = reinterpret_cast<decltype(tbl.glUniform4f)>(resolve_proc("glUniform4f"));
    tbl.glGenVertexArrays = reinterpret_cast<decltype(tbl.glGenVertexArrays)>(resolve_proc("glGenVertexArrays"));
    tbl.glBindVertexArray = reinterpret_cast<decltype(tbl.glBindVertexArray)>(resolve_proc("glBindVertexArray"));
    tbl.glDeleteVertexArrays = reinterpret_cast<decltype(tbl.glDeleteVertexArrays)>(resolve_proc("glDeleteVertexArrays"));
    tbl.glGenBuffers = reinterpret_cast<decltype(tbl.glGenBuffers)>(resolve_proc("glGenBuffers"));
    tbl.glBindBuffer = reinterpret_cast<decltype(tbl.glBindBuffer)>(resolve_proc("glBindBuffer"));
    tbl.glBufferData = reinterpret_cast<decltype(tbl.glBufferData)>(resolve_proc("glBufferData"));
    tbl.glDeleteBuffers = reinterpret_cast<decltype(tbl.glDeleteBuffers)>(resolve_proc("glDeleteBuffers"));
    tbl.glGenTextures = reinterpret_cast<decltype(tbl.glGenTextures)>(resolve_proc("glGenTextures"));
    tbl.glBindTexture = reinterpret_cast<decltype(tbl.glBindTexture)>(resolve_proc("glBindTexture"));
    tbl.glTexParameteri = reinterpret_cast<decltype(tbl.glTexParameteri)>(resolve_proc("glTexParameteri"));
    tbl.glTexImage2D = reinterpret_cast<decltype(tbl.glTexImage2D)>(resolve_proc("glTexImage2D"));
    tbl.glTexSubImage2D = reinterpret_cast<decltype(tbl.glTexSubImage2D)>(resolve_proc("glTexSubImage2D"));
    tbl.glDeleteTextures = reinterpret_cast<decltype(tbl.glDeleteTextures)>(resolve_proc("glDeleteTextures"));
    tbl.glEnable = reinterpret_cast<decltype(tbl.glEnable)>(resolve_proc("glEnable"));
    tbl.glDisable = reinterpret_cast<decltype(tbl.glDisable)>(resolve_proc("glDisable"));
    tbl.glBlendFunc = reinterpret_cast<decltype(tbl.glBlendFunc)>(resolve_proc("glBlendFunc"));
    tbl.glViewport = reinterpret_cast<decltype(tbl.glViewport)>(resolve_proc("glViewport"));
    tbl.glClearColor = reinterpret_cast<decltype(tbl.glClearColor)>(resolve_proc("glClearColor"));
    tbl.glClear = reinterpret_cast<decltype(tbl.glClear)>(resolve_proc("glClear"));
    tbl.glDrawArrays = reinterpret_cast<decltype(tbl.glDrawArrays)>(resolve_proc("glDrawArrays"));
    tbl.glEnableVertexAttribArray = reinterpret_cast<decltype(tbl.glEnableVertexAttribArray)>(resolve_proc("glEnableVertexAttribArray"));
    tbl.glVertexAttribPointer = reinterpret_cast<decltype(tbl.glVertexAttribPointer)>(resolve_proc("glVertexAttribPointer"));
    tbl.glActiveTexture = reinterpret_cast<decltype(tbl.glActiveTexture)>(resolve_proc("glActiveTexture"));
    tbl.glGenFramebuffers = reinterpret_cast<decltype(tbl.glGenFramebuffers)>(resolve_proc("glGenFramebuffers"));
    tbl.glBindFramebuffer = reinterpret_cast<decltype(tbl.glBindFramebuffer)>(resolve_proc("glBindFramebuffer"));
    tbl.glFramebufferTexture2D = reinterpret_cast<decltype(tbl.glFramebufferTexture2D)>(resolve_proc("glFramebufferTexture2D"));
    tbl.glDeleteFramebuffers = reinterpret_cast<decltype(tbl.glDeleteFramebuffers)>(resolve_proc("glDeleteFramebuffers"));
    tbl.glCheckFramebufferStatus = reinterpret_cast<decltype(tbl.glCheckFramebufferStatus)>(resolve_proc("glCheckFramebufferStatus"));
    tbl.glReadPixels = reinterpret_cast<decltype(tbl.glReadPixels)>(resolve_proc("glReadPixels"));
    tbl.glGetError = reinterpret_cast<decltype(tbl.glGetError)>(resolve_proc("glGetError"));

    if (!tbl.is_complete()) {
        out_diagnostic = "Incomplete OpenGL 3.3 entry points; falling back to software renderer";
        return false;
    }
    const char* ver = reinterpret_cast<const char*>(tbl.glGetString(kGlVersionEnum));
    int major = 0;
    int minor = 0;
    if (!parse_gl_major_minor(ver, major, minor) || major < 3 || (major == 3 && minor < 3)) {
        out_diagnostic = "OpenGL version < 3.3 Core; falling back to software renderer";
        return false;
    }
    out_table = tbl;
    out_diagnostic = std::string("OpenGL ") + (ver != nullptr ? ver : "3.3") + " Core active";
    return true;
#else
    out_table = Gl33FunctionTable{};
    out_diagnostic = "No active OpenGL 3.3 Core context provided; falling back to software renderer";
    return false;
#endif
}

// ---------------------------------------------------------------------------
// OpenGl33RenderBackend
// ---------------------------------------------------------------------------

OpenGl33RenderBackend::OpenGl33RenderBackend() {
    if (probe_current_gl33_table(gl_, diagnostic_)) {
        gl_context_available_ = true;
        fallback_active_ = false;
    } else {
        gl_context_available_ = false;
        fallback_active_ = true;
    }
}

OpenGl33RenderBackend::OpenGl33RenderBackend(const Gl33FunctionTable& custom_table)
    : gl_(custom_table), has_custom_table_(true) {
    if (!gl_.is_complete()) {
        activate_software_fallback("Incomplete custom OpenGL 3.3 function table");
        return;
    }
    const char* ver = reinterpret_cast<const char*>(gl_.glGetString(kGlVersionEnum));
    int major = 0;
    int minor = 0;
    if (!parse_gl_major_minor(ver, major, minor) || major < 3 || (major == 3 && minor < 3)) {
        activate_software_fallback("OpenGL version below 3.3 Core");
        return;
    }
    gl_context_available_ = true;
    fallback_active_ = false;
    diagnostic_ = std::string("OpenGL ") + (ver != nullptr ? ver : "3.3") + " Core active";
}

OpenGl33RenderBackend::~OpenGl33RenderBackend() {
    release_gl_resources();
}

void OpenGl33RenderBackend::activate_software_fallback(std::string reason) {
    release_gl_resources();
    gl_context_available_ = false;
    fallback_active_ = true;
    diagnostic_ = std::move(reason);
}

void OpenGl33RenderBackend::release_gl_resources() noexcept {
    if (!gl_.is_complete()) {
        lighting_program_ = 0u;
        particle_program_ = 0u;
        postprocess_program_ = 0u;
        custom_postprocess_program_ = 0u;
        quad_vao_ = 0u;
        quad_vbo_ = 0u;
        particle_vao_ = 0u;
        particle_vbo_ = 0u;
        scene_texture_ = 0u;
        lit_fbo_ = 0u;
        lit_texture_ = 0u;
        post_fbo_ = 0u;
        post_texture_ = 0u;
        return;
    }
    gl_.glBindFramebuffer(kGlFramebuffer, 0u);
    if (lighting_program_ != 0u) {
        gl_.glDeleteProgram(lighting_program_);
        lighting_program_ = 0u;
    }
    if (particle_program_ != 0u) {
        gl_.glDeleteProgram(particle_program_);
        particle_program_ = 0u;
    }
    if (postprocess_program_ != 0u) {
        gl_.glDeleteProgram(postprocess_program_);
        postprocess_program_ = 0u;
    }
    if (custom_postprocess_program_ != 0u) {
        gl_.glDeleteProgram(custom_postprocess_program_);
        custom_postprocess_program_ = 0u;
    }
    if (quad_vbo_ != 0u) {
        gl_.glDeleteBuffers(1, &quad_vbo_);
        quad_vbo_ = 0u;
    }
    if (quad_vao_ != 0u) {
        gl_.glDeleteVertexArrays(1, &quad_vao_);
        quad_vao_ = 0u;
    }
    if (particle_vbo_ != 0u) {
        gl_.glDeleteBuffers(1, &particle_vbo_);
        particle_vbo_ = 0u;
    }
    if (particle_vao_ != 0u) {
        gl_.glDeleteVertexArrays(1, &particle_vao_);
        particle_vao_ = 0u;
    }
    if (scene_texture_ != 0u) {
        gl_.glDeleteTextures(1, &scene_texture_);
        scene_texture_ = 0u;
    }
    if (lit_texture_ != 0u) {
        gl_.glDeleteTextures(1, &lit_texture_);
        lit_texture_ = 0u;
    }
    if (post_texture_ != 0u) {
        gl_.glDeleteTextures(1, &post_texture_);
        post_texture_ = 0u;
    }
    if (lit_fbo_ != 0u) {
        gl_.glDeleteFramebuffers(1, &lit_fbo_);
        lit_fbo_ = 0u;
    }
    if (post_fbo_ != 0u) {
        gl_.glDeleteFramebuffers(1, &post_fbo_);
        post_fbo_ = 0u;
    }
}

bool OpenGl33RenderBackend::compile_program(
    const std::string& vs_src,
    const std::string& fs_src,
    unsigned int& out_program) {
    if (!gl_.is_complete()) {
        return false;
    }
    const unsigned int vs = gl_.glCreateShader(kGlVertexShader);
    const unsigned int fs = gl_.glCreateShader(kGlFragmentShader);
    if (vs == 0u || fs == 0u) {
        if (vs != 0u) {
            gl_.glDeleteShader(vs);
        }
        if (fs != 0u) {
            gl_.glDeleteShader(fs);
        }
        return false;
    }

    const char* vs_ptr = vs_src.c_str();
    const char* fs_ptr = fs_src.c_str();
    gl_.glShaderSource(vs, 1, &vs_ptr, nullptr);
    gl_.glCompileShader(vs);
    int vs_ok = 0;
    gl_.glGetShaderiv(vs, kGlCompileStatus, &vs_ok);

    gl_.glShaderSource(fs, 1, &fs_ptr, nullptr);
    gl_.glCompileShader(fs);
    int fs_ok = 0;
    gl_.glGetShaderiv(fs, kGlCompileStatus, &fs_ok);

    if (vs_ok == 0 || fs_ok == 0) {
        gl_.glDeleteShader(vs);
        gl_.glDeleteShader(fs);
        return false;
    }

    const unsigned int prog = gl_.glCreateProgram();
    if (prog == 0u) {
        gl_.glDeleteShader(vs);
        gl_.glDeleteShader(fs);
        return false;
    }
    gl_.glAttachShader(prog, vs);
    gl_.glAttachShader(prog, fs);
    gl_.glLinkProgram(prog);
    int link_ok = 0;
    gl_.glGetProgramiv(prog, kGlLinkStatus, &link_ok);
    gl_.glDeleteShader(vs);
    gl_.glDeleteShader(fs);

    if (link_ok == 0) {
        gl_.glDeleteProgram(prog);
        return false;
    }
    ++compiled_shader_count_;
    out_program = prog;
    return true;
}

bool OpenGl33RenderBackend::compile_all_pipelines() {
    unsigned int new_lighting = 0u;
    unsigned int new_particle = 0u;
    unsigned int new_post = 0u;

    if (!compile_program(
            emit_glsl_330_lighting_vertex_shader(),
            emit_glsl_330_lighting_fragment_shader(),
            new_lighting)) {
        return false;
    }
    if (!compile_program(
            emit_glsl_330_particle_vertex_shader(),
            emit_glsl_330_particle_fragment_shader(),
            new_particle)) {
        gl_.glDeleteProgram(new_lighting);
        return false;
    }
    if (!compile_program(
            emit_glsl_330_vertex_shader(),
            emit_hd2d_postprocess_fragment_shader(shader_preset_),
            new_post)) {
        gl_.glDeleteProgram(new_lighting);
        gl_.glDeleteProgram(new_particle);
        return false;
    }

    if (lighting_program_ != 0u) {
        gl_.glDeleteProgram(lighting_program_);
    }
    if (particle_program_ != 0u) {
        gl_.glDeleteProgram(particle_program_);
    }
    if (postprocess_program_ != 0u) {
        gl_.glDeleteProgram(postprocess_program_);
    }

    lighting_program_ = new_lighting;
    particle_program_ = new_particle;
    postprocess_program_ = new_post;
    refresh_postprocess_uniform_locations();
    return true;
}

void OpenGl33RenderBackend::refresh_postprocess_uniform_locations() noexcept {
    if (fallback_active_ || !using_custom_fragment_shader_ ||
        custom_postprocess_program_ == 0u || !gl_.glGetUniformLocation) {
        u_time_sec_loc_ = -1;
        u_ball_uv_loc_ = -1;
        u_camera_shake_loc_ = -1;
        u_boss_intensity_loc_ = -1;
        u_bloom_boost_loc_ = -1;
        u_vignette_strength_loc_ = -1;
        u_grade_warmth_loc_ = -1;
        return;
    }
    u_time_sec_loc_ = gl_.glGetUniformLocation(custom_postprocess_program_, "u_time_sec");
    u_ball_uv_loc_ = gl_.glGetUniformLocation(custom_postprocess_program_, "u_ball_uv");
    u_camera_shake_loc_ = gl_.glGetUniformLocation(custom_postprocess_program_, "u_camera_shake");
    u_boss_intensity_loc_ = gl_.glGetUniformLocation(custom_postprocess_program_, "u_boss_intensity");
    u_bloom_boost_loc_ = gl_.glGetUniformLocation(custom_postprocess_program_, "u_bloom_boost");
    u_vignette_strength_loc_ = gl_.glGetUniformLocation(custom_postprocess_program_, "u_vignette_strength");
    u_grade_warmth_loc_ = gl_.glGetUniformLocation(custom_postprocess_program_, "u_grade_warmth");
}

RenderBackendKind OpenGl33RenderBackend::kind() const noexcept {
    return fallback_active_ ? RenderBackendKind::software_reference : RenderBackendKind::opengl_33_core;
}

RenderBackendCapabilities OpenGl33RenderBackend::capabilities() const {
    return RenderBackendCapabilities{
        kind(),
        !fallback_active_,
        gl_context_available_,
        fallback_active_,
        diagnostic_
    };
}

bool OpenGl33RenderBackend::initialize(int width, int height, ClassicPixelFormat format) {
    if (!software_backend_.initialize(width, height, format)) {
        return false;
    }
    width_ = width;
    height_ = height;
    format_ = format;

    if (fallback_active_) {
        return true;
    }

    gpu_readback_surface_ = ClassicRgbaSurface::create(width, height, format);

    if (lighting_program_ == 0u || particle_program_ == 0u || postprocess_program_ == 0u) {
        if (!compile_all_pipelines()) {
            activate_software_fallback("GLSL 330 shader compilation failed; falling back to software");
            return true;
        }
    }

    if (quad_vao_ == 0u) {
        gl_.glGenVertexArrays(1, &quad_vao_);
        gl_.glGenBuffers(1, &quad_vbo_);
        gl_.glGenVertexArrays(1, &particle_vao_);
        gl_.glGenBuffers(1, &particle_vbo_);
        gl_.glGenTextures(1, &scene_texture_);
        gl_.glGenTextures(1, &lit_texture_);
        gl_.glGenTextures(1, &post_texture_);
        gl_.glGenFramebuffers(1, &lit_fbo_);
        gl_.glGenFramebuffers(1, &post_fbo_);
    }

    static constexpr float kFullscreenQuad[24] = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 1.0f
    };
    gl_.glBindVertexArray(quad_vao_);
    gl_.glBindBuffer(kGlArrayBuffer, quad_vbo_);
    gl_.glBufferData(kGlArrayBuffer, sizeof(kFullscreenQuad), kFullscreenQuad, kGlStaticDraw);
    gl_.glEnableVertexAttribArray(0u);
    gl_.glVertexAttribPointer(0u, 2, kGlFloat, 0u, static_cast<int>(4u * sizeof(float)), nullptr);
    gl_.glEnableVertexAttribArray(1u);
    gl_.glVertexAttribPointer(
        1u, 2, kGlFloat, 0u, static_cast<int>(4u * sizeof(float)),
        reinterpret_cast<const void*>(2u * sizeof(float)));

    static constexpr float kInitPoint[2] = {0.0f, 0.0f};
    gl_.glBindVertexArray(particle_vao_);
    gl_.glBindBuffer(kGlArrayBuffer, particle_vbo_);
    gl_.glBufferData(kGlArrayBuffer, sizeof(kInitPoint), kInitPoint, kGlDynamicDraw);
    gl_.glEnableVertexAttribArray(0u);
    gl_.glVertexAttribPointer(0u, 2, kGlFloat, 0u, static_cast<int>(2u * sizeof(float)), nullptr);
    gl_.glBindVertexArray(0u);

    const auto setup_tex = [&](unsigned int tex) {
        gl_.glBindTexture(kGlTexture2D, tex);
        gl_.glTexParameteri(kGlTexture2D, kGlTextureMinFilter, static_cast<int>(kGlNearest));
        gl_.glTexParameteri(kGlTexture2D, kGlTextureMagFilter, static_cast<int>(kGlNearest));
        gl_.glTexParameteri(kGlTexture2D, kGlTextureWrapS, static_cast<int>(kGlClampToEdge));
        gl_.glTexParameteri(kGlTexture2D, kGlTextureWrapT, static_cast<int>(kGlClampToEdge));
        gl_.glTexImage2D(kGlTexture2D, 0, static_cast<int>(kGlRgba8), width_, height_, 0, kGlRgba, kGlUnsignedByte, nullptr);
    };
    setup_tex(scene_texture_);
    setup_tex(lit_texture_);
    setup_tex(post_texture_);

    gl_.glBindFramebuffer(kGlFramebuffer, lit_fbo_);
    gl_.glFramebufferTexture2D(kGlFramebuffer, kGlColorAttachment0, kGlTexture2D, lit_texture_, 0);
    const unsigned int lit_status = gl_.glCheckFramebufferStatus(kGlFramebuffer);

    gl_.glBindFramebuffer(kGlFramebuffer, post_fbo_);
    gl_.glFramebufferTexture2D(kGlFramebuffer, kGlColorAttachment0, kGlTexture2D, post_texture_, 0);
    const unsigned int post_status = gl_.glCheckFramebufferStatus(kGlFramebuffer);
    gl_.glBindFramebuffer(kGlFramebuffer, 0u);

    if (lit_status != kGlFramebufferComplete || post_status != kGlFramebufferComplete) {
        activate_software_fallback("OpenGL 3.3 FBO incomplete; falling back to software");
        return true;
    }

    last_gl_error_ = gl_.glGetError();
    return true;
}

bool OpenGl33RenderBackend::resize(int width, int height) {
    return initialize(width, height, format_);
}

bool OpenGl33RenderBackend::set_shader_preset(const ClassicShaderPreset& preset) {
    if (!software_backend_.set_shader_preset(preset)) {
        return false;
    }
    shader_preset_ = preset;
    using_custom_fragment_shader_ = false;
    custom_glsl_source_.clear();
    if (fallback_active_) {
        return true;
    }
    unsigned int new_post = 0u;
    if (!compile_program(
            emit_glsl_330_vertex_shader(),
            emit_hd2d_postprocess_fragment_shader(shader_preset_),
            new_post)) {
        activate_software_fallback("GLSL 330 preset shader compilation failed; falling back to software");
        return true;
    }
    if (custom_postprocess_program_ != 0u) {
        gl_.glDeleteProgram(custom_postprocess_program_);
        custom_postprocess_program_ = 0u;
    }
    if (postprocess_program_ != 0u) {
        gl_.glDeleteProgram(postprocess_program_);
    }
    postprocess_program_ = new_post;
    refresh_postprocess_uniform_locations();
    return true;
}

bool OpenGl33RenderBackend::set_custom_fragment_shader(
    std::string_view glsl_source,
    std::string& out_error) {
    if (!validate_sandboxed_glsl_330_fragment_shader(glsl_source, out_error)) {
        ++custom_shader_rollback_count_;
        return false;
    }
    if (fallback_active_) {
        custom_glsl_source_.assign(glsl_source);
        using_custom_fragment_shader_ = true;
        out_error.clear();
        return true;
    }
    unsigned int new_post = 0u;
    if (!compile_program(
            emit_glsl_330_vertex_shader(),
            std::string(glsl_source),
            new_post)) {
        ++custom_shader_rollback_count_;
        out_error = "Custom GLSL 330 fragment shader failed to compile; rolled back to built-in shader";
        if (postprocess_program_ == 0u) {
            unsigned int builtin_post = 0u;
            if (compile_program(
                    emit_glsl_330_vertex_shader(),
                    emit_hd2d_postprocess_fragment_shader(shader_preset_),
                    builtin_post)) {
                postprocess_program_ = builtin_post;
            }
        }
        if (custom_postprocess_program_ != 0u) {
            gl_.glDeleteProgram(custom_postprocess_program_);
            custom_postprocess_program_ = 0u;
        }
        custom_glsl_source_.clear();
        using_custom_fragment_shader_ = false;
        refresh_postprocess_uniform_locations();
        return false;
    }
    if (custom_postprocess_program_ != 0u) {
        gl_.glDeleteProgram(custom_postprocess_program_);
    }
    custom_postprocess_program_ = new_post;
    custom_glsl_source_.assign(glsl_source);
    using_custom_fragment_shader_ = true;
    refresh_postprocess_uniform_locations();
    out_error.clear();
    return true;
}

void OpenGl33RenderBackend::clear_custom_fragment_shader() {
    using_custom_fragment_shader_ = false;
    custom_glsl_source_.clear();
    if (!fallback_active_ && gl_.is_complete()) {
        if (custom_postprocess_program_ != 0u) {
            gl_.glDeleteProgram(custom_postprocess_program_);
            custom_postprocess_program_ = 0u;
        }
        if (postprocess_program_ == 0u) {
            unsigned int builtin_post = 0u;
            if (compile_program(
                    emit_glsl_330_vertex_shader(),
                    emit_hd2d_postprocess_fragment_shader(shader_preset_),
                    builtin_post)) {
                postprocess_program_ = builtin_post;
            }
        }
        refresh_postprocess_uniform_locations();
    }
}

bool OpenGl33RenderBackend::execute(const RenderCommandList& commands) {
    if (fallback_active_) {
        return software_backend_.execute(commands);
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
    struct GpuRimSpriteBox {
        float u = 0.0f;
        float v = 0.0f;
        float hu = 0.0f;
        float hv = 0.0f;
    };
    std::array<GpuRimSpriteBox, kMaxGpuBillboardShadows> rim_boxes{};
    std::size_t rim_box_count = 0u;
    float scan_cam_x = 0.0f;
    float scan_cam_y = 0.0f;
    std::vector<RenderPointLightPayload> lights;
    std::vector<RenderSpotLightPayload> spot_lights;
    std::vector<RenderParticlePayload> particles;
    commands.for_each([&](const RenderCommand& cmd) {
        if (cmd.type == RenderCommandType::set_environment_lighting) {
            env = cmd.lighting;
        } else if (cmd.type == RenderCommandType::set_camera_offset) {
            cam_x = cmd.camera_offset.offset_x;
            cam_y = cmd.camera_offset.offset_y;
            scan_cam_x = cam_x;
            scan_cam_y = cam_y;
        } else if (cmd.type == RenderCommandType::set_custom_uniforms) {
            custom_uniforms = cmd.custom_uniforms;
            has_custom_uniforms = true;
        } else if (cmd.type == RenderCommandType::set_perspective_camera) {
            perspective_cam = sanitize_render_perspective_camera(cmd.perspective_camera);
        } else if (cmd.type == RenderCommandType::set_sprite_rim) {
            sprite_rim = sanitize_render_sprite_rim(cmd.sprite_rim);
        } else if (cmd.type == RenderCommandType::set_dof_bloom) {
            dof_bloom = sanitize_render_dof_bloom(cmd.dof_bloom);
        } else if (cmd.type == RenderCommandType::set_color_grade) {
            color_grade = sanitize_render_color_grade(cmd.color_grade);
        } else if (cmd.type == RenderCommandType::set_atmosphere) {
            atmosphere = sanitize_render_atmosphere(cmd.atmosphere);
        } else if (cmd.type == RenderCommandType::draw_sprite_quad) {
            if (rim_box_count < rim_boxes.size() && width_ > 0 && height_ > 0) {
                const float inv_w = 1.0f / static_cast<float>(width_);
                const float inv_h = 1.0f / static_cast<float>(height_);
                const float qw = std::max(2.0f, std::round(cmd.sprite_quad.w));
                const float qh = std::max(2.0f, std::round(cmd.sprite_quad.h));
                const float qx0 = std::round(cmd.sprite_quad.x - cmd.sprite_quad.anchor_x + scan_cam_x);
                const float qy0 = std::round(cmd.sprite_quad.y - cmd.sprite_quad.anchor_y + scan_cam_y);
                rim_boxes[rim_box_count++] = GpuRimSpriteBox{
                    (qx0 + 0.5f * qw) * inv_w,
                    1.0f - (qy0 + 0.5f * qh) * inv_h,
                    (0.5f * qw) * inv_w,
                    (0.5f * qh) * inv_h
                };
            }
        } else if (cmd.type == RenderCommandType::add_point_light && lights.size() < kMaxGpuPointLights) {
            lights.push_back(cmd.point_light);
        } else if (cmd.type == RenderCommandType::add_spot_light && spot_lights.size() < kMaxGpuSpotLights) {
            spot_lights.push_back(cmd.spot_light);
        } else if (cmd.type == RenderCommandType::draw_particle) {
            particles.push_back(cmd.particle);
        }
    });

    std::array<RenderBillboardShadowSpec, kMaxGpuBillboardShadows> billboard_shadows{};
    std::size_t billboard_shadow_count = 0u;
    const bool hd2d_sorted =
        perspective_cam.pitch_tilt_deg > 0.0001f ||
        perspective_cam.ground_shadow_strength > 0.0001f;
    if (hd2d_sorted) {
        if (!software_backend_.execute_base_geometry_sorted_hd2d(
                commands,
                perspective_cam,
                billboard_shadows.data(),
                billboard_shadows.size(),
                billboard_shadow_count,
                false,
                false)) {
            return false;
        }
    } else if (!software_backend_.execute_base_geometry_only(commands)) {
        return false;
    }

    if (!has_custom_uniforms) {
        custom_uniforms.camera_shake_x = cam_x;
        custom_uniforms.camera_shake_y = cam_y;
    }
    last_custom_uniforms_ = custom_uniforms;
    last_perspective_camera_ = perspective_cam;
    last_hd2d_shadow_count_ = billboard_shadow_count;
    last_sprite_rim_ = sprite_rim;
    last_dof_bloom_ = dof_bloom;
    last_color_grade_ = color_grade;
    last_atmosphere_ = atmosphere;

    // Upload bottom-up RGBA base scene so OpenGL texture UV (0,0)=bottom-left matches FBO orientation.
    const std::vector<std::uint8_t> rgba_upload = software_backend_.raw_surface().to_rgba_bytes(true);
    gl_.glActiveTexture(kGlTexture0);
    gl_.glBindTexture(kGlTexture2D, scene_texture_);
    gl_.glTexSubImage2D(kGlTexture2D, 0, 0, 0, width_, height_, kGlRgba, kGlUnsignedByte, rgba_upload.data());

    // Pass 1: 2D ambient & multi-point-light shader pass into lit_fbo_.
    gl_.glBindFramebuffer(kGlFramebuffer, lit_fbo_);
    gl_.glViewport(0, 0, width_, height_);
    gl_.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    gl_.glClear(kGlColorBufferBit);
    gl_.glDisable(kGlBlend);
    gl_.glBindVertexArray(quad_vao_);
    gl_.glUseProgram(lighting_program_);
    gl_.glUniform1i(gl_.glGetUniformLocation(lighting_program_, "uSceneTex"), 0);
    gl_.glUniform2f(gl_.glGetUniformLocation(lighting_program_, "uCanvasSize"),
        static_cast<float>(width_), static_cast<float>(height_));
    gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, "uAmbient"),
        env.ambient_r, env.ambient_g, env.ambient_b, env.ambient_intensity);
    gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, "uFlash"),
        env.flash_r, env.flash_g, env.flash_b, env.flash_alpha);
    gl_.glUniform1f(gl_.glGetUniformLocation(lighting_program_, "uVignetteBoost"), env.vignette_boost);
    gl_.glUniform1f(gl_.glGetUniformLocation(lighting_program_, "uDesaturate"), env.desaturate);
    gl_.glUniform1f(gl_.glGetUniformLocation(lighting_program_, "uChromaticPulse"), env.chromatic_pulse);
    gl_.glUniform1f(gl_.glGetUniformLocation(lighting_program_, "uContrastBoost"), env.contrast_boost);
    gl_.glUniform1i(gl_.glGetUniformLocation(lighting_program_, "uLightCount"), static_cast<int>(lights.size()));
    for (std::size_t i = 0u; i < lights.size(); ++i) {
        char pos_name[32];
        char col_name[32];
        std::snprintf(pos_name, sizeof(pos_name), "uLightPosRadius[%u]", static_cast<unsigned>(i));
        std::snprintf(col_name, sizeof(col_name), "uLightColorIntensity[%u]", static_cast<unsigned>(i));
        gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, pos_name),
            lights[i].x + cam_x, lights[i].y + cam_y, lights[i].radius, 0.0f);
        gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, col_name),
            lights[i].r, lights[i].g, lights[i].b, lights[i].intensity);
    }
    gl_.glUniform1i(gl_.glGetUniformLocation(lighting_program_, "uSpotLightCount"),
        static_cast<int>(spot_lights.size()));
    for (std::size_t j = 0u; j < spot_lights.size(); ++j) {
        char pos_name[32];
        char dir_name[32];
        char col_name[36];
        std::snprintf(pos_name, sizeof(pos_name), "uSpotLightPosRange[%u]", static_cast<unsigned>(j));
        std::snprintf(dir_name, sizeof(dir_name), "uSpotLightDirCos[%u]", static_cast<unsigned>(j));
        std::snprintf(col_name, sizeof(col_name), "uSpotLightColorIntensity[%u]", static_cast<unsigned>(j));
        gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, pos_name),
            spot_lights[j].x + cam_x, spot_lights[j].y + cam_y, spot_lights[j].range, spot_lights[j].cos_outer);
        gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, dir_name),
            spot_lights[j].dir_x, spot_lights[j].dir_y, spot_lights[j].cos_inner, 0.0f);
        gl_.glUniform4f(gl_.glGetUniformLocation(lighting_program_, col_name),
            spot_lights[j].r, spot_lights[j].g, spot_lights[j].b, spot_lights[j].intensity);
    }
    gl_.glDrawArrays(kGlTriangles, 0, 6);
    ++lighting_pass_count_;

    // Pass 2: Additive particle pass into lit_fbo_.
    if (!particles.empty()) {
        gl_.glEnable(kGlBlend);
        gl_.glEnable(kGlProgramPointSize);
        gl_.glBindVertexArray(particle_vao_);
        gl_.glBindBuffer(kGlArrayBuffer, particle_vbo_);
        gl_.glUseProgram(particle_program_);
        gl_.glUniform2f(gl_.glGetUniformLocation(particle_program_, "uCanvasSize"),
            static_cast<float>(width_), static_cast<float>(height_));
        for (const RenderParticlePayload& pt : particles) {
            const float pos[2] = {pt.x + cam_x, pt.y + cam_y};
            gl_.glBufferData(kGlArrayBuffer, sizeof(pos), pos, kGlDynamicDraw);
            if (pt.additive) {
                gl_.glBlendFunc(kGlSrcAlpha, kGlOne);
            } else {
                gl_.glBlendFunc(kGlSrcAlpha, kGlOneMinusSrcAlpha);
            }
            gl_.glUniform1f(gl_.glGetUniformLocation(particle_program_, "uPointSize"), pt.size_px);
            gl_.glUniform4f(gl_.glGetUniformLocation(particle_program_, "uParticleColor"),
                static_cast<float>(pt.color.r) / 255.0f,
                static_cast<float>(pt.color.g) / 255.0f,
                static_cast<float>(pt.color.b) / 255.0f,
                static_cast<float>(pt.color.a) / 255.0f);
            gl_.glDrawArrays(kGlPoints, 0, 1);
        }
        gl_.glDisable(kGlProgramPointSize);
        gl_.glDisable(kGlBlend);
        ++particle_pass_count_;
    }

    // Pass 3: ClassicShaderPreset / custom GLSL 330 post-processing pass from lit_texture_ into post_fbo_.
    const bool use_custom_shader =
        using_custom_fragment_shader_ &&
        custom_postprocess_program_ != 0u &&
        custom_uniforms.custom_shader_enabled;
    const unsigned int active_post_prog =
        use_custom_shader ? custom_postprocess_program_ : postprocess_program_;
    gl_.glBindFramebuffer(kGlFramebuffer, post_fbo_);
    gl_.glBindTexture(kGlTexture2D, lit_texture_);
    gl_.glBindVertexArray(quad_vao_);
    gl_.glUseProgram(active_post_prog);
    gl_.glUniform1i(gl_.glGetUniformLocation(active_post_prog, "uTexture"), 0);
    gl_.glUniform2f(gl_.glGetUniformLocation(active_post_prog, "uSourceSize"),
        static_cast<float>(width_), static_cast<float>(height_));
    gl_.glUniform2f(gl_.glGetUniformLocation(active_post_prog, "uOutputSize"),
        static_cast<float>(width_), static_cast<float>(height_));
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uScanlineStrength"),
        shader_preset_.scanline_strength);
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uMaskStrength"),
        shader_preset_.mask_strength);
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uCurvature"),
        shader_preset_.curvature);
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uBloomStrength"),
        shader_preset_.bloom_strength);
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uGamma"),
        shader_preset_.gamma);
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uSaturation"),
        shader_preset_.saturation);
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uWarmth"),
        shader_preset_.warmth);
    gl_.glUniform1f(gl_.glGetUniformLocation(active_post_prog, "uVignetteStrength"),
        shader_preset_.vignette_strength);
    auto set_opt_f = [&](const char* name, float v) noexcept {
        if (!gl_.glGetUniformLocation || !gl_.glUniform1f) {
            return;
        }
        const int loc = gl_.glGetUniformLocation(active_post_prog, name);
        if (loc >= 0) {
            gl_.glUniform1f(loc, v);
        }
    };
    set_opt_f("uHd2dPitchTiltDeg", perspective_cam.pitch_tilt_deg);
    set_opt_f("uHd2dFovDeg", perspective_cam.fov_deg);
    set_opt_f("uHd2dCameraHeight", perspective_cam.camera_height);
    set_opt_f("uHd2dDofFocalDistance", perspective_cam.dof_focal_distance);
    set_opt_f("uHd2dDofStrength", perspective_cam.dof_strength);
    set_opt_f("uHd2dHorizonFogDensity", perspective_cam.horizon_fog_density);
    if (gl_.glGetUniformLocation && gl_.glUniform3f) {
        const int fog_col_loc = gl_.glGetUniformLocation(active_post_prog, "uHd2dHorizonFogColor");
        if (fog_col_loc >= 0) {
            const RenderHorizonFogColor fog_rgb = compute_hd2d_horizon_fog_color(env);
            gl_.glUniform3f(fog_col_loc, fog_rgb.r, fog_rgb.g, fog_rgb.b);
        }
    }
    set_opt_f("uHd2dGroundShadowStrength", perspective_cam.ground_shadow_strength);
    set_opt_f("uHd2dShadowSoftness", perspective_cam.shadow_softness);
    set_opt_f("uHd2dAmbientContrast", perspective_cam.ambient_contrast);
    set_opt_f("uHd2dFocalY", dof_bloom.focal_y);
    set_opt_f("uHd2dFocalBand", dof_bloom.focal_band);
    set_opt_f("uHd2dBloomThreshold", dof_bloom.bloom_threshold);
    set_opt_f("uHd2dBloomKnee", dof_bloom.bloom_knee);
    set_opt_f("uHd2dGradeVignette", color_grade.vignette_strength);
    if (gl_.glGetUniformLocation && gl_.glUniform3f) {
        const int st_loc = gl_.glGetUniformLocation(active_post_prog, "uHd2dShadowTint");
        if (st_loc >= 0) {
            gl_.glUniform3f(st_loc, color_grade.shadow_tint_r, color_grade.shadow_tint_g, color_grade.shadow_tint_b);
        }
    }
    set_opt_f("uHd2dGradeSaturation", color_grade.saturation);
    set_opt_f("uHd2dGradeContrast", color_grade.contrast);
    set_opt_f("uHd2dAtmosSkyMix", atmosphere.sky_horizon_mix);
    set_opt_f("uHd2dAtmosSunShaft", atmosphere.sun_shaft_intensity);
    set_opt_f("uHd2dAtmosSunAzimuthDeg", atmosphere.sun_azimuth_deg);
    set_opt_f("uHd2dAtmosWeatherSheen", atmosphere.weather_sheen);
    if (gl_.glGetUniformLocation && gl_.glUniform1i) {
        const int shadow_cnt_loc = gl_.glGetUniformLocation(active_post_prog, "uHd2dShadowCount");
        if (shadow_cnt_loc >= 0) {
            gl_.glUniform1i(shadow_cnt_loc, static_cast<int>(billboard_shadow_count));
        }
        if (billboard_shadow_count > 0u && width_ > 0 && height_ > 0) {
            const float inv_w = 1.0f / static_cast<float>(width_);
            const float inv_h = 1.0f / static_cast<float>(height_);
            for (std::size_t si = 0u; si < billboard_shadow_count; ++si) {
                const RenderBillboardShadowSpec& sh = billboard_shadows[si];
                char sh_name[32];
                char op_name[36];
                std::snprintf(sh_name, sizeof(sh_name), "uHd2dShadows[%u]", static_cast<unsigned>(si));
                std::snprintf(op_name, sizeof(op_name), "uHd2dShadowOpacities[%u]", static_cast<unsigned>(si));
                const int sh_loc = gl_.glGetUniformLocation(active_post_prog, sh_name);
                if (sh_loc >= 0 && gl_.glUniform4f) {
                    const float u = sh.ground_x * inv_w;
                    const float v = 1.0f - (sh.ground_y * inv_h);
                    gl_.glUniform4f(sh_loc, u, v, sh.radius_x * inv_w, sh.radius_y * inv_h);
                }
                const int op_loc = gl_.glGetUniformLocation(active_post_prog, op_name);
                if (op_loc >= 0 && gl_.glUniform1f) {
                    gl_.glUniform1f(op_loc, sh.opacity);
                }
            }
        }
    }
    set_opt_f("uHd2dRimIntensity", sprite_rim.intensity);
    set_opt_f("uHd2dRimThicknessPx", sprite_rim.thickness_px);
    if (gl_.glGetUniformLocation && gl_.glUniform3f) {
        const int rim_col_loc = gl_.glGetUniformLocation(active_post_prog, "uHd2dRimColor");
        if (rim_col_loc >= 0) {
            gl_.glUniform3f(rim_col_loc, sprite_rim.r, sprite_rim.g, sprite_rim.b);
        }
    }
    if (gl_.glGetUniformLocation && gl_.glUniform2f) {
        const int rim_dir_loc = gl_.glGetUniformLocation(active_post_prog, "uHd2dRimDir");
        if (rim_dir_loc >= 0) {
            const float rad = sprite_rim.angle_deg * 0.017453292519943295f;
            gl_.glUniform2f(rim_dir_loc, std::cos(rad), -std::sin(rad));
        }
    }
    if (gl_.glGetUniformLocation && gl_.glUniform1i) {
        const int rim_cnt_loc = gl_.glGetUniformLocation(active_post_prog, "uHd2dRimSpriteCount");
        if (rim_cnt_loc >= 0) {
            const std::size_t active_rim_boxes = is_sprite_rim_active(sprite_rim) ? rim_box_count : 0u;
            gl_.glUniform1i(rim_cnt_loc, static_cast<int>(active_rim_boxes));
            if (active_rim_boxes > 0u && gl_.glUniform4f) {
                for (std::size_t ri = 0u; ri < active_rim_boxes; ++ri) {
                    char rb_name[32];
                    std::snprintf(rb_name, sizeof(rb_name), "uHd2dRimSprites[%u]", static_cast<unsigned>(ri));
                    const int rb_loc = gl_.glGetUniformLocation(active_post_prog, rb_name);
                    if (rb_loc >= 0) {
                        const GpuRimSpriteBox& b = rim_boxes[ri];
                        gl_.glUniform4f(rb_loc, b.u, b.v, b.hu, b.hv);
                    }
                }
            }
        }
    }
    if (use_custom_shader) {
        if (u_time_sec_loc_ >= 0) {
            gl_.glUniform1f(u_time_sec_loc_, custom_uniforms.time_sec);
        }
        if (u_ball_uv_loc_ >= 0) {
            gl_.glUniform2f(u_ball_uv_loc_, custom_uniforms.ball_u, custom_uniforms.ball_v);
        }
        if (u_camera_shake_loc_ >= 0) {
            gl_.glUniform2f(u_camera_shake_loc_, custom_uniforms.camera_shake_x, custom_uniforms.camera_shake_y);
        }
        if (u_boss_intensity_loc_ >= 0) {
            gl_.glUniform1f(u_boss_intensity_loc_, custom_uniforms.boss_intensity);
        }
        if (u_bloom_boost_loc_ >= 0) {
            gl_.glUniform1f(u_bloom_boost_loc_, custom_uniforms.bloom_boost);
        }
        if (u_vignette_strength_loc_ >= 0) {
            gl_.glUniform1f(u_vignette_strength_loc_, custom_uniforms.vignette_strength);
        }
        if (u_grade_warmth_loc_ >= 0) {
            gl_.glUniform1f(u_grade_warmth_loc_, custom_uniforms.grade_warmth);
        }
    }
    gl_.glDrawArrays(kGlTriangles, 0, 6);
    ++postprocess_pass_count_;

    // Read back rendered pixels from post_fbo_ into top-down gpu_readback_surface_.
    std::vector<std::uint8_t> bottom_up(
        static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4u, 0u);
    gl_.glReadPixels(0, 0, width_, height_, kGlRgba, kGlUnsignedByte, bottom_up.data());
    gl_.glBindFramebuffer(kGlFramebuffer, 0u);

    const std::size_t row_bytes = static_cast<std::size_t>(width_) * 4u;
    for (int y = 0; y < height_; ++y) {
        const std::uint8_t* src_row = bottom_up.data() + static_cast<std::size_t>(height_ - 1 - y) * row_bytes;
        std::uint8_t* dst_row = gpu_readback_surface_.row_bytes(y);
        if (format_ == ClassicPixelFormat::rgba8888) {
            std::memcpy(dst_row, src_row, row_bytes);
        } else {
            for (int x = 0; x < width_; ++x) {
                dst_row[static_cast<std::size_t>(x) * 4u + 0u] = src_row[static_cast<std::size_t>(x) * 4u + 2u];
                dst_row[static_cast<std::size_t>(x) * 4u + 1u] = src_row[static_cast<std::size_t>(x) * 4u + 1u];
                dst_row[static_cast<std::size_t>(x) * 4u + 2u] = src_row[static_cast<std::size_t>(x) * 4u + 0u];
                dst_row[static_cast<std::size_t>(x) * 4u + 3u] = src_row[static_cast<std::size_t>(x) * 4u + 3u];
            }
        }
    }

    last_gl_error_ = gl_.glGetError();
    return last_gl_error_ == 0u;
}

const ClassicRgbaSurface* OpenGl33RenderBackend::present_surface() const noexcept {
    if (fallback_active_) {
        return software_backend_.present_surface();
    }
    return gpu_readback_surface_.empty() ? nullptr : &gpu_readback_surface_;
}

std::unique_ptr<IRenderBackend> create_render_backend(RenderBackendKind preferred_kind) {
    if (preferred_kind == RenderBackendKind::opengl_33_core) {
        return std::make_unique<OpenGl33RenderBackend>();
    }
    return std::make_unique<SoftwareRenderBackend>();
}

} // namespace captain
