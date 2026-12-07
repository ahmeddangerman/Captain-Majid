#include "captain/hd2d_gl_postprocess.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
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
constexpr unsigned int kGlTexture2D = 0x0DE1u;
constexpr unsigned int kGlTexture3D = 0x806Fu;
constexpr unsigned int kGlTexture0 = 0x84C0u;
constexpr unsigned int kGlTexture1 = 0x84C1u;
constexpr unsigned int kGlTexture2 = 0x84C2u;
constexpr unsigned int kGlTextureMinFilter = 0x2801u;
constexpr unsigned int kGlTextureMagFilter = 0x2800u;
constexpr unsigned int kGlTextureWrapS = 0x2802u;
constexpr unsigned int kGlTextureWrapT = 0x2803u;
constexpr unsigned int kGlTextureWrapR = 0x8072u;
constexpr unsigned int kGlClampToEdge = 0x812Fu;
constexpr unsigned int kGlNearest = 0x2600u;
constexpr unsigned int kGlLinear = 0x2601u;
constexpr unsigned int kGlRed = 0x1903u;
constexpr unsigned int kGlR32F = 0x822Eu;
constexpr unsigned int kGlRgba = 0x1908u;
constexpr unsigned int kGlRgba8 = 0x8058u;
constexpr unsigned int kGlUnsignedByte = 0x1401u;
constexpr unsigned int kGlFloat = 0x1406u;
constexpr unsigned int kGlBlend = 0x0BE2u;
constexpr unsigned int kGlDepthTest = 0x0B71u;
constexpr unsigned int kGlTriangles = 0x0004u;
constexpr unsigned int kGlFramebuffer = 0x8D40u;
constexpr unsigned int kGlColorAttachment0 = 0x8CE0u;
constexpr unsigned int kGlFramebufferComplete = 0x8CD5u;

constexpr std::uint64_t kFnvOffset = 14695981039346656037ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

void set_err(std::string* err, std::string_view msg) {
    if (err != nullptr) {
        *err = std::string(msg);
    }
}

float clampf(float v, float lo, float hi) noexcept {
    if (!std::isfinite(v)) {
        return lo;
    }
    return std::max(lo, std::min(hi, v));
}

float clamp01(float v) noexcept {
    return clampf(v, 0.0f, 1.0f);
}

std::uint8_t float_to_u8(float v) noexcept {
    const float clamped = clamp01(v) * 255.0f;
    const int iv = static_cast<int>(std::lround(clamped));
    if (iv <= 0) {
        return 0u;
    }
    if (iv >= 255) {
        return 255u;
    }
    return static_cast<std::uint8_t>(iv);
}

std::uint64_t fnv_bytes(std::uint64_t h, const void* ptr, std::size_t n) noexcept {
    const auto* bytes = static_cast<const unsigned char*>(ptr);
    for (std::size_t i = 0u; i < n; ++i) {
        h ^= static_cast<std::uint64_t>(bytes[i]);
        h *= kFnvPrime;
    }
    return h;
}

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

bool validate_glsl_330_common(
    std::string_view source,
    std::string& out_stripped,
    std::string* error_out) {
    if (source.empty()) {
        set_err(error_out, "GLSL 330 shader source is empty");
        return false;
    }
    if (source.size() > kHd2dGlMaxShaderBytes) {
        set_err(error_out, "GLSL 330 shader exceeds 64 KiB limit");
        return false;
    }
    std::size_t line_count = 1u;
    for (const char ch : source) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (ch == '\n') {
            ++line_count;
            if (line_count > 1024u) {
                set_err(error_out, "GLSL 330 shader exceeds 1024-line limit");
                return false;
            }
        }
        if ((u < 0x20u && ch != '\n' && ch != '\r' && ch != '\t') || u == 0x7Fu) {
            set_err(error_out, "GLSL 330 shader contains disallowed control bytes");
            return false;
        }
    }

    std::string stripped = strip_glsl_comments(source);
    const std::size_t first_non_ws = stripped.find_first_not_of(" \t\r\n");
    if (first_non_ws == std::string::npos) {
        set_err(error_out, "GLSL 330 shader contains no code");
        return false;
    }
    if (stripped.compare(first_non_ws, 17u, "#version 330 core") != 0) {
        set_err(error_out, "GLSL 330 shader must begin with '#version 330 core'");
        return false;
    }
    const std::size_t after_ver = first_non_ws + 17u;
    if (after_ver < stripped.size() &&
        stripped[after_ver] != '\n' &&
        stripped[after_ver] != '\r' &&
        stripped[after_ver] != ' ' &&
        stripped[after_ver] != '\t') {
        set_err(error_out, "GLSL 330 '#version 330 core' directive must end at whitespace/newline");
        return false;
    }
    if (stripped.find("#version", after_ver) != std::string::npos) {
        set_err(error_out, "Duplicate '#version' directive disallowed in GLSL 330 shader");
        return false;
    }

    std::size_t line_start = after_ver;
    while (line_start < stripped.size()) {
        std::size_t line_end = stripped.find('\n', line_start);
        if (line_end == std::string::npos) {
            line_end = stripped.size();
        }
        const std::string_view line = std::string_view(stripped).substr(line_start, line_end - line_start);
        const std::size_t ls = line.find_first_not_of(" \t\r");
        if (ls != std::string_view::npos && line[ls] == '#') {
            const std::size_t kw = line.find_first_not_of(" \t", ls + 1u);
            if (kw != std::string_view::npos) {
                std::size_t ke = kw;
                while (ke < line.size() && is_glsl_ident_char(line[ke])) {
                    ++ke;
                }
                const std::string_view dir_kw = line.substr(kw, ke - kw);
                if (dir_kw == "include" || dir_kw == "extension" ||
                    dir_kw == "pragma" || dir_kw == "line" ||
                    dir_kw == "version" || dir_kw == "undef") {
                    set_err(error_out, std::string("Forbidden GLSL preprocessor directive: #") + std::string(dir_kw));
                    return false;
                }
            }
        }
        line_start = (line_end < stripped.size()) ? (line_end + 1u) : stripped.size();
    }

    if (stripped.find("__") != std::string::npos) {
        set_err(error_out, "Reserved '__' identifier disallowed in GLSL 330 shader");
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
            set_err(error_out, std::string("Forbidden GLSL construct: ") + tok);
            return false;
        }
    }

    if (stripped.find("void main") == std::string::npos) {
        set_err(error_out, "GLSL 330 shader must define 'void main()'");
        return false;
    }

    out_stripped = std::move(stripped);
    return true;
}

void read_pixel_rgb01(
    const std::uint8_t* rgba,
    std::uint32_t w,
    std::uint32_t h,
    int x,
    int y,
    float& out_r,
    float& out_g,
    float& out_b) noexcept {
    const int cx = std::clamp(x, 0, static_cast<int>(w) - 1);
    const int cy = std::clamp(y, 0, static_cast<int>(h) - 1);
    const std::size_t idx = (static_cast<std::size_t>(cy) * static_cast<std::size_t>(w) +
                             static_cast<std::size_t>(cx)) * 4u;
    constexpr float kInv255 = 1.0f / 255.0f;
    out_r = static_cast<float>(rgba[idx + 0u]) * kInv255;
    out_g = static_cast<float>(rgba[idx + 1u]) * kInv255;
    out_b = static_cast<float>(rgba[idx + 2u]) * kInv255;
}

float read_depth01(
    const float* depth,
    std::uint32_t w,
    std::uint32_t h,
    int x,
    int y) noexcept {
    const int cx = std::clamp(x, 0, static_cast<int>(w) - 1);
    const int cy = std::clamp(y, 0, static_cast<int>(h) - 1);
    const std::size_t idx = static_cast<std::size_t>(cy) * static_cast<std::size_t>(w) +
                            static_cast<std::size_t>(cx);
    return clamp01(depth[idx]);
}

void eval_bloom_tap_rgb(
    float r,
    float g,
    float b,
    float thresh,
    float& out_r,
    float& out_g,
    float& out_b) noexcept {
    const float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    const float excess = std::max(0.0f, lum - thresh);
    const float scale = excess / std::max(lum, 0.0001f);
    out_r = r * scale;
    out_g = g * scale;
    out_b = b * scale;
}

} // namespace

bool Hd2dGl33Dispatch::is_complete() const noexcept {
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
           glTexImage3D != nullptr &&
           glTexSubImage3D != nullptr &&
           glDeleteTextures != nullptr &&
           glDisable != nullptr &&
           glViewport != nullptr &&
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

bool probe_current_hd2d_gl33_dispatch(Hd2dGl33Dispatch& out_dispatch, std::string& out_diagnostic) {
#ifdef _WIN32
    HMODULE opengl_dll = GetModuleHandleA("opengl32.dll");
    if (opengl_dll == nullptr) {
        opengl_dll = LoadLibraryA("opengl32.dll");
    }
    if (opengl_dll == nullptr) {
        out_dispatch = Hd2dGl33Dispatch{};
        out_diagnostic = "opengl32.dll unavailable; CPU fallback active";
        return false;
    }

    using WglGetCurrentContextFn = void* (WINAPI*)(void);
    using WglGetProcAddressFn = void* (WINAPI*)(const char*);
    auto wgl_get_ctx = reinterpret_cast<WglGetCurrentContextFn>(
        reinterpret_cast<void*>(GetProcAddress(opengl_dll, "wglGetCurrentContext")));
    auto wgl_get_proc = reinterpret_cast<WglGetProcAddressFn>(
        reinterpret_cast<void*>(GetProcAddress(opengl_dll, "wglGetProcAddress")));

    if (wgl_get_ctx == nullptr || wgl_get_proc == nullptr || wgl_get_ctx() == nullptr) {
        out_dispatch = Hd2dGl33Dispatch{};
        out_diagnostic = "No active OpenGL 3.3 Core context; CPU fallback active";
        return false;
    }

    auto resolve_proc = [&](const char* name) -> void* {
        void* fn = wgl_get_proc(name);
        const std::uintptr_t addr = reinterpret_cast<std::uintptr_t>(fn);
        if (fn == nullptr || addr <= 3u || addr == static_cast<std::uintptr_t>(-1)) {
            fn = reinterpret_cast<void*>(GetProcAddress(opengl_dll, name));
        }
        return fn;
    };

    Hd2dGl33Dispatch tbl{};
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
    tbl.glTexImage3D = reinterpret_cast<decltype(tbl.glTexImage3D)>(resolve_proc("glTexImage3D"));
    tbl.glTexSubImage3D = reinterpret_cast<decltype(tbl.glTexSubImage3D)>(resolve_proc("glTexSubImage3D"));
    tbl.glDeleteTextures = reinterpret_cast<decltype(tbl.glDeleteTextures)>(resolve_proc("glDeleteTextures"));
    tbl.glDisable = reinterpret_cast<decltype(tbl.glDisable)>(resolve_proc("glDisable"));
    tbl.glViewport = reinterpret_cast<decltype(tbl.glViewport)>(resolve_proc("glViewport"));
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
        out_dispatch = Hd2dGl33Dispatch{};
        out_diagnostic = "Incomplete OpenGL 3.3 Core / 3D texture entry points; CPU fallback active";
        return false;
    }

    const char* ver = reinterpret_cast<const char*>(tbl.glGetString(kGlVersionEnum));
    int major = 0;
    int minor = 0;
    if (!parse_gl_major_minor(ver, major, minor) || major < 3 || (major == 3 && minor < 3)) {
        out_dispatch = Hd2dGl33Dispatch{};
        out_diagnostic = "OpenGL version < 3.3 Core; CPU fallback active";
        return false;
    }

    out_dispatch = tbl;
    out_diagnostic = std::string("OpenGL ") + (ver != nullptr ? ver : "3.3") + " Core active";
    return true;
#else
    out_dispatch = Hd2dGl33Dispatch{};
    out_diagnostic = "POSIX headless build without active GL context; CPU fallback active";
    return false;
#endif
}

Hd2dGlOffscreenContext::~Hd2dGlOffscreenContext() {
    destroy();
}

bool Hd2dGlOffscreenContext::create(std::string* diagnostic_out) {
    destroy();
#ifdef _WIN32
    HMODULE ogl = LoadLibraryA("opengl32.dll");
    HMODULE user32 = LoadLibraryA("user32.dll");
    HMODULE gdi32 = LoadLibraryA("gdi32.dll");
    opengl_dll_ = ogl;
    user32_dll_ = user32;
    gdi32_dll_ = gdi32;
    if (ogl == nullptr || user32 == nullptr || gdi32 == nullptr) {
        diagnostic_ = "opengl32/user32/gdi32 unavailable";
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }

    using RegisterClassExAFn = ATOM(WINAPI*)(const WNDCLASSEXA*);
    using UnregisterClassAFn = BOOL(WINAPI*)(LPCSTR, HINSTANCE);
    using CreateWindowExAFn = HWND(WINAPI*)(DWORD, LPCSTR, LPCSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID);
    using DestroyWindowFn = BOOL(WINAPI*)(HWND);
    using GetDCFn = HDC(WINAPI*)(HWND);
    using ReleaseDCFn = int(WINAPI*)(HWND, HDC);
    using DefWindowProcAFn = LRESULT(WINAPI*)(HWND, UINT, WPARAM, LPARAM);
    using ChoosePixelFormatFn = int(WINAPI*)(HDC, const PIXELFORMATDESCRIPTOR*);
    using SetPixelFormatFn = BOOL(WINAPI*)(HDC, int, const PIXELFORMATDESCRIPTOR*);
    using WglCreateContextFn = HGLRC(WINAPI*)(HDC);
    using WglDeleteContextFn = BOOL(WINAPI*)(HGLRC);
    using WglMakeCurrentFn = BOOL(WINAPI*)(HDC, HGLRC);
    using WglGetProcAddressFn = PROC(WINAPI*)(LPCSTR);
    using WglCreateContextAttribsArbFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

    auto p_RegisterClassExA = reinterpret_cast<RegisterClassExAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "RegisterClassExA")));
    auto p_UnregisterClassA = reinterpret_cast<UnregisterClassAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "UnregisterClassA")));
    auto p_CreateWindowExA = reinterpret_cast<CreateWindowExAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "CreateWindowExA")));
    auto p_DestroyWindow = reinterpret_cast<DestroyWindowFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "DestroyWindow")));
    auto p_GetDC = reinterpret_cast<GetDCFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "GetDC")));
    auto p_ReleaseDC = reinterpret_cast<ReleaseDCFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "ReleaseDC")));
    auto p_DefWindowProcA = reinterpret_cast<DefWindowProcAFn>(
        reinterpret_cast<void*>(GetProcAddress(user32, "DefWindowProcA")));
    auto p_ChoosePixelFormat = reinterpret_cast<ChoosePixelFormatFn>(
        reinterpret_cast<void*>(GetProcAddress(gdi32, "ChoosePixelFormat")));
    auto p_SetPixelFormat = reinterpret_cast<SetPixelFormatFn>(
        reinterpret_cast<void*>(GetProcAddress(gdi32, "SetPixelFormat")));
    auto p_wglCreateContext = reinterpret_cast<WglCreateContextFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglCreateContext")));
    auto p_wglDeleteContext = reinterpret_cast<WglDeleteContextFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglDeleteContext")));
    auto p_wglMakeCurrent = reinterpret_cast<WglMakeCurrentFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglMakeCurrent")));
    auto p_wglGetProcAddress = reinterpret_cast<WglGetProcAddressFn>(
        reinterpret_cast<void*>(GetProcAddress(ogl, "wglGetProcAddress")));

    if (p_RegisterClassExA == nullptr || p_UnregisterClassA == nullptr ||
        p_CreateWindowExA == nullptr || p_DestroyWindow == nullptr ||
        p_GetDC == nullptr || p_ReleaseDC == nullptr || p_DefWindowProcA == nullptr ||
        p_ChoosePixelFormat == nullptr || p_SetPixelFormat == nullptr ||
        p_wglCreateContext == nullptr || p_wglDeleteContext == nullptr ||
        p_wglMakeCurrent == nullptr || p_wglGetProcAddress == nullptr) {
        diagnostic_ = "Win32 WGL entry points unavailable";
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = p_DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "CaptainHd2dGl33ProbeClass";
    (void)p_RegisterClassExA(&wc);

    HWND hwnd = p_CreateWindowExA(
        0, wc.lpszClassName, "Hd2dGl33Probe", WS_OVERLAPPEDWINDOW,
        0, 0, 128, 128, nullptr, nullptr, wc.hInstance, nullptr);
    if (hwnd == nullptr) {
        p_UnregisterClassA(wc.lpszClassName, wc.hInstance);
        diagnostic_ = "Offscreen probe window unavailable";
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }
    hwnd_ = hwnd;

    HDC hdc = p_GetDC(hwnd);
    if (hdc == nullptr) {
        diagnostic_ = "Offscreen probe DC unavailable";
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }
    hdc_ = hdc;

    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.iLayerType = PFD_MAIN_PLANE;

    const int pf = p_ChoosePixelFormat(hdc, &pfd);
    if (pf == 0 || !p_SetPixelFormat(hdc, pf, &pfd)) {
        diagnostic_ = "WGL pixel format unavailable";
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }

    HGLRC legacy_ctx = p_wglCreateContext(hdc);
    if (legacy_ctx == nullptr || !p_wglMakeCurrent(hdc, legacy_ctx)) {
        if (legacy_ctx != nullptr) {
            p_wglDeleteContext(legacy_ctx);
        }
        diagnostic_ = "Legacy WGL context creation failed";
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }

    auto p_wglCreateContextAttribsARB = reinterpret_cast<WglCreateContextAttribsArbFn>(
        reinterpret_cast<void*>(p_wglGetProcAddress("wglCreateContextAttribsARB")));
    HGLRC core_ctx = nullptr;
    if (p_wglCreateContextAttribsARB != nullptr) {
        constexpr int kWglContextMajorVersionArb = 0x2091;
        constexpr int kWglContextMinorVersionArb = 0x2092;
        constexpr int kWglContextProfileMaskArb = 0x9126;
        constexpr int kWglContextCoreProfileBitArb = 0x00000001;
        const int attribs[] = {
            kWglContextMajorVersionArb, 3,
            kWglContextMinorVersionArb, 3,
            kWglContextProfileMaskArb, kWglContextCoreProfileBitArb,
            0
        };
        core_ctx = p_wglCreateContextAttribsARB(hdc, nullptr, attribs);
    }

    if (core_ctx == nullptr || !p_wglMakeCurrent(hdc, core_ctx)) {
        if (core_ctx != nullptr) {
            p_wglDeleteContext(core_ctx);
        }
        p_wglMakeCurrent(nullptr, nullptr);
        p_wglDeleteContext(legacy_ctx);
        diagnostic_ = "OpenGL 3.3 Core WGL context unavailable on headless host";
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }
    p_wglDeleteContext(legacy_ctx);
    hglrc_ = core_ctx;

    Hd2dGl33Dispatch probed{};
    std::string probe_diag;
    if (!probe_current_hd2d_gl33_dispatch(probed, probe_diag)) {
        diagnostic_ = probe_diag;
        destroy();
        set_err(diagnostic_out, diagnostic_);
        return false;
    }

    valid_ = true;
    diagnostic_ = std::move(probe_diag);
    set_err(diagnostic_out, diagnostic_);
    return true;
#else
    diagnostic_ = "Win32 WGL offscreen context unavailable on POSIX host";
    set_err(diagnostic_out, diagnostic_);
    return false;
#endif
}

void Hd2dGlOffscreenContext::destroy() noexcept {
#ifdef _WIN32
    HMODULE ogl = static_cast<HMODULE>(opengl_dll_);
    HMODULE user32 = static_cast<HMODULE>(user32_dll_);
    HMODULE gdi32 = static_cast<HMODULE>(gdi32_dll_);

    if (ogl != nullptr) {
        using WglDeleteContextFn = BOOL(WINAPI*)(HGLRC);
        using WglMakeCurrentFn = BOOL(WINAPI*)(HDC, HGLRC);
        auto p_wglDeleteContext = reinterpret_cast<WglDeleteContextFn>(
            reinterpret_cast<void*>(GetProcAddress(ogl, "wglDeleteContext")));
        auto p_wglMakeCurrent = reinterpret_cast<WglMakeCurrentFn>(
            reinterpret_cast<void*>(GetProcAddress(ogl, "wglMakeCurrent")));
        if (p_wglMakeCurrent != nullptr && hglrc_ != nullptr) {
            p_wglMakeCurrent(nullptr, nullptr);
        }
        if (p_wglDeleteContext != nullptr && hglrc_ != nullptr) {
            p_wglDeleteContext(static_cast<HGLRC>(hglrc_));
        }
    }
    hglrc_ = nullptr;

    if (user32 != nullptr) {
        using ReleaseDCFn = int(WINAPI*)(HWND, HDC);
        using DestroyWindowFn = BOOL(WINAPI*)(HWND);
        using UnregisterClassAFn = BOOL(WINAPI*)(LPCSTR, HINSTANCE);
        auto p_ReleaseDC = reinterpret_cast<ReleaseDCFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "ReleaseDC")));
        auto p_DestroyWindow = reinterpret_cast<DestroyWindowFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "DestroyWindow")));
        auto p_UnregisterClassA = reinterpret_cast<UnregisterClassAFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "UnregisterClassA")));
        if (p_ReleaseDC != nullptr && hwnd_ != nullptr && hdc_ != nullptr) {
            p_ReleaseDC(static_cast<HWND>(hwnd_), static_cast<HDC>(hdc_));
        }
        if (p_DestroyWindow != nullptr && hwnd_ != nullptr) {
            p_DestroyWindow(static_cast<HWND>(hwnd_));
        }
        if (p_UnregisterClassA != nullptr) {
            p_UnregisterClassA("CaptainHd2dGl33ProbeClass", GetModuleHandleA(nullptr));
        }
    }
    hdc_ = nullptr;
    hwnd_ = nullptr;

    if (gdi32 != nullptr) {
        FreeLibrary(gdi32);
    }
    if (user32 != nullptr) {
        FreeLibrary(user32);
    }
    if (ogl != nullptr) {
        FreeLibrary(ogl);
    }
    gdi32_dll_ = nullptr;
    user32_dll_ = nullptr;
    opengl_dll_ = nullptr;
#endif
    valid_ = false;
}

Hd2dGlPostprocessUniforms pack_hd2d_gl_postprocess_uniforms(
    const Hd2dToyboxLookSpec& spec,
    std::uint32_t width,
    std::uint32_t height,
    Hd2dToyboxCompareMode compare_mode,
    float split_ratio,
    const Hd2dCubeLut3D* active_lut) noexcept {
    Hd2dGlPostprocessUniforms u{};
    const std::uint32_t safe_w = std::max<std::uint32_t>(1u, width);
    const std::uint32_t safe_h = std::max<std::uint32_t>(1u, height);
    u.width = static_cast<float>(safe_w);
    u.height = static_cast<float>(safe_h);
    u.texel_size_x = 1.0f / u.width;
    u.texel_size_y = 1.0f / u.height;

    u.dof_enabled = spec.dof_enabled ? 1 : 0;
    u.focal_distance = clampf(spec.focal_distance, 0.0f, 1.0f);
    u.aperture_blur = clampf(spec.aperture_blur, 0.0f, 1.0f);
    u.near_falloff = clampf(spec.near_falloff, 0.02f, 1.0f);
    u.far_falloff = clampf(spec.far_falloff, 0.02f, 1.0f);

    u.bloom_threshold = clampf(spec.bloom_threshold, 0.10f, 1.0f);
    u.bloom_intensity = clampf(spec.bloom_intensity, 0.0f, 2.0f);
    u.rim_light_strength = clampf(spec.rim_light_strength, 0.0f, 2.0f);
    u.floodlight_intensity = clampf(spec.floodlight_intensity, 0.0f, 2.0f);

    u.ambient_r = clampf(spec.ambient_r, 0.10f, 1.80f);
    u.ambient_g = clampf(spec.ambient_g, 0.10f, 1.80f);
    u.ambient_b = clampf(spec.ambient_b, 0.10f, 1.80f);
    u.contrast = clampf(spec.contrast, 0.50f, 1.80f);
    u.saturation = clampf(spec.saturation, 0.0f, 2.0f);
    u.warmth = clampf(spec.warmth, -1.0f, 1.0f);

    if (active_lut != nullptr && active_lut->is_valid()) {
        u.lut_intensity = clamp01(spec.lut_intensity);
        u.lut_size = static_cast<float>(active_lut->size);
        u.lut_domain_min_r = active_lut->domain_min.r;
        u.lut_domain_min_g = active_lut->domain_min.g;
        u.lut_domain_min_b = active_lut->domain_min.b;
        u.lut_domain_max_r = active_lut->domain_max.r;
        u.lut_domain_max_g = active_lut->domain_max.g;
        u.lut_domain_max_b = active_lut->domain_max.b;
    } else {
        u.lut_intensity = 0.0f;
        u.lut_size = 0.0f;
    }

    u.compare_mode = static_cast<std::int32_t>(compare_mode);
    u.split_ratio = clamp01(split_ratio);
    u.show_pixel_grid = spec.show_pixel_grid ? 1 : 0;
    return u;
}

std::string emit_hd2d_gl33_postprocess_vertex_shader() {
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

std::string emit_hd2d_gl33_postprocess_fragment_shader() {
    return
        "#version 330 core\n"
        "in vec2 vTexCoord;\n"
        "out vec4 FragColor;\n"
        "uniform sampler2D uSceneTex;\n"
        "uniform sampler2D uDepthTex;\n"
        "uniform sampler3D uLutTex;\n"
        "uniform vec2 uResolution;\n"
        "uniform vec2 uTexelSize;\n"
        "uniform int uDofEnabled;\n"
        "uniform float uFocalDistance;\n"
        "uniform float uApertureBlur;\n"
        "uniform float uNearFalloff;\n"
        "uniform float uFarFalloff;\n"
        "uniform float uBloomThreshold;\n"
        "uniform float uBloomIntensity;\n"
        "uniform float uRimLightStrength;\n"
        "uniform float uFloodlightIntensity;\n"
        "uniform vec3 uAmbient;\n"
        "uniform float uContrast;\n"
        "uniform float uSaturation;\n"
        "uniform float uWarmth;\n"
        "uniform float uLutIntensity;\n"
        "uniform float uLutSize;\n"
        "uniform vec3 uLutDomainMin;\n"
        "uniform vec3 uLutDomainMax;\n"
        "uniform int uCompareMode;\n"
        "uniform float uSplitRatio;\n"
        "uniform int uShowPixelGrid;\n"
        "vec3 evalBloomTap(vec3 c, float thresh) {\n"
        "    float lum = dot(c, vec3(0.2126, 0.7152, 0.0722));\n"
        "    float excess = max(0.0, lum - thresh);\n"
        "    return c * (excess / max(lum, 0.0001));\n"
        "}\n"
        "void main() {\n"
        "    vec2 halfTexel = 0.5 * uTexelSize;\n"
        "    vec2 minUv = halfTexel;\n"
        "    vec2 maxUv = max(halfTexel, vec2(1.0) - halfTexel);\n"
        "    vec2 centerUv = clamp(vTexCoord, minUv, maxUv);\n"
        "    vec4 baseSample = texture(uSceneTex, centerUv);\n"
        "    int ix = int(floor(clamp(vTexCoord.x, 0.0, 0.999999) * uResolution.x));\n"
        "    int iy = int(floor(clamp(vTexCoord.y, 0.0, 0.999999) * uResolution.y));\n"
        "    int splitX = int(floor(clamp(uSplitRatio, 0.0, 1.0) * uResolution.x + 0.5));\n"
        "    vec3 col = baseSample.rgb;\n"
        "    if (uCompareMode != 2) {\n"
        "        float depth = texture(uDepthTex, centerUv).r;\n"
        "        if (uDofEnabled != 0 && uApertureBlur > 0.01) {\n"
        "            float dist = depth - uFocalDistance;\n"
        "            float normCoc = (dist < 0.0)\n"
        "                ? clamp((-dist) / max(uNearFalloff, 0.001), 0.0, 1.0)\n"
        "                : clamp(dist / max(uFarFalloff, 0.001), 0.0, 1.0);\n"
        "            float coc = normCoc * clamp(uApertureBlur, 0.0, 1.0);\n"
        "            if (coc >= 0.05) {\n"
        "                float stepPx = max(1.0, floor(coc * 3.0 + 0.5));\n"
        "                vec3 acc = vec3(0.0);\n"
        "                for (int oy = -2; oy <= 2; ++oy) {\n"
        "                    for (int ox = -2; ox <= 2; ++ox) {\n"
        "                        vec2 tapUv = clamp(centerUv + vec2(float(ox), float(oy)) * stepPx * uTexelSize, minUv, maxUv);\n"
        "                        acc += texture(uSceneTex, tapUv).rgb;\n"
        "                    }\n"
        "                }\n"
        "                col = mix(col, acc * 0.04, coc);\n"
        "            }\n"
        "        }\n"
        "        if (uRimLightStrength > 0.01) {\n"
        "            float dL = texture(uDepthTex, clamp(centerUv + vec2(-1.0, 0.0) * uTexelSize, minUv, maxUv)).r;\n"
        "            float dR = texture(uDepthTex, clamp(centerUv + vec2( 1.0, 0.0) * uTexelSize, minUv, maxUv)).r;\n"
        "            float dU = texture(uDepthTex, clamp(centerUv + vec2( 0.0,-1.0) * uTexelSize, minUv, maxUv)).r;\n"
        "            float dD = texture(uDepthTex, clamp(centerUv + vec2( 0.0, 1.0) * uTexelSize, minUv, maxUv)).r;\n"
        "            float maxNeighbor = max(max(dL, dR), max(dU, dD));\n"
        "            float edge = clamp((maxNeighbor - depth - 0.04) * 6.0, 0.0, 1.0);\n"
        "            if (edge > 0.0001) {\n"
        "                vec3 rimColor = vec3(\n"
        "                    0.85 + max(0.0, uWarmth) * 0.25,\n"
        "                    0.90,\n"
        "                    0.95 - max(0.0, uWarmth) * 0.25);\n"
        "                col = clamp(col + rimColor * (edge * uRimLightStrength * 0.28), 0.0, 1.0);\n"
        "            }\n"
        "        }\n"
        "        if (uBloomIntensity > 0.01) {\n"
        "            vec3 selfLift = evalBloomTap(col, uBloomThreshold);\n"
        "            vec3 bL = evalBloomTap(texture(uSceneTex, clamp(centerUv + vec2(-2.0, 0.0) * uTexelSize, minUv, maxUv)).rgb, uBloomThreshold);\n"
        "            vec3 bR = evalBloomTap(texture(uSceneTex, clamp(centerUv + vec2( 2.0, 0.0) * uTexelSize, minUv, maxUv)).rgb, uBloomThreshold);\n"
        "            vec3 bU = evalBloomTap(texture(uSceneTex, clamp(centerUv + vec2( 0.0,-2.0) * uTexelSize, minUv, maxUv)).rgb, uBloomThreshold);\n"
        "            vec3 bD = evalBloomTap(texture(uSceneTex, clamp(centerUv + vec2( 0.0, 2.0) * uTexelSize, minUv, maxUv)).rgb, uBloomThreshold);\n"
        "            vec3 halo = 0.25 * (bL + bR + bU + bD);\n"
        "            col = clamp(col + (selfLift * 0.45 + halo * 0.35) * uBloomIntensity, 0.0, 1.0);\n"
        "        }\n"
        "        float floodBoost = 1.0 + clamp(uFloodlightIntensity, 0.0, 2.0) * 0.04;\n"
        "        col = clamp(col * clamp(uAmbient, 0.0, 2.0) * floodBoost, 0.0, 1.0);\n"
        "        col = clamp((col - vec3(0.5)) * uContrast + vec3(0.5), 0.0, 1.0);\n"
        "        float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));\n"
        "        col = vec3(luma) + (col - vec3(luma)) * uSaturation;\n"
        "        col += vec3(uWarmth * 0.08, uWarmth * 0.02, -uWarmth * 0.08);\n"
        "        col = clamp(col, 0.0, 1.0);\n"
        "        if (uLutIntensity > 0.001 && uLutSize >= 2.0) {\n"
        "            vec3 domSpan = max(uLutDomainMax - uLutDomainMin, vec3(0.00001));\n"
        "            vec3 lutNorm = clamp((col - uLutDomainMin) / domSpan, 0.0, 1.0);\n"
        "            vec3 lutCoord = (lutNorm * (uLutSize - 1.0) + 0.5) / uLutSize;\n"
        "            vec3 lutCol = clamp(texture(uLutTex, lutCoord).rgb, 0.0, 1.0);\n"
        "            col = mix(col, lutCol, clamp(uLutIntensity, 0.0, 1.0));\n"
        "        }\n"
        "        if (uShowPixelGrid != 0) {\n"
        "            bool gx = (ix - (ix / 3) * 3) == 0;\n"
        "            bool gy = (iy - (iy / 3) * 3) == 0;\n"
        "            if (gx || gy) {\n"
        "                float atten = (gx && gy) ? 0.80 : 0.88;\n"
        "                col *= atten;\n"
        "            }\n"
        "        }\n"
        "        if (uCompareMode == 3) {\n"
        "            if (ix + 1 >= splitX && ix <= splitX + 1) {\n"
        "                col = vec3(250.0 / 255.0);\n"
        "            } else if (ix < splitX) {\n"
        "                col = baseSample.rgb;\n"
        "            }\n"
        "        }\n"
        "    }\n"
        "    FragColor = vec4(clamp(col, 0.0, 1.0), baseSample.a);\n"
        "}\n";
}

bool validate_hd2d_gl33_vertex_shader_source(
    std::string_view source,
    std::string* error_out) {
    std::string stripped;
    if (!validate_glsl_330_common(source, stripped, error_out)) {
        return false;
    }
    if (!contains_glsl_token(stripped, "gl_Position")) {
        set_err(error_out, "GLSL 330 vertex shader must assign 'gl_Position'");
        return false;
    }
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool validate_hd2d_gl33_fragment_shader_source(
    std::string_view source,
    bool require_builtin_uniforms,
    std::string* error_out) {
    std::string stripped;
    if (!validate_glsl_330_common(source, stripped, error_out)) {
        return false;
    }
    if (stripped.find("FragColor") == std::string::npos &&
        stripped.find("out vec4") == std::string::npos) {
        set_err(error_out, "GLSL 330 fragment shader must declare/write fragment color output");
        return false;
    }
    if (require_builtin_uniforms) {
        static constexpr const char* kRequiredUniforms[] = {
            "uSceneTex",
            "uDepthTex",
            "uLutTex",
            "uDofEnabled",
            "uFocalDistance",
            "uApertureBlur",
            "uNearFalloff",
            "uFarFalloff",
            "uBloomThreshold",
            "uBloomIntensity",
            "uRimLightStrength",
            "uAmbient",
            "uContrast",
            "uSaturation",
            "uWarmth",
            "uLutIntensity",
            "uCompareMode",
            "uSplitRatio"
        };
        for (const char* u : kRequiredUniforms) {
            if (!contains_glsl_token(stripped, u)) {
                set_err(error_out, std::string("Missing required HD-2D GLSL uniform: ") + u);
                return false;
            }
        }
    }
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool pack_hd2d_cube_lut_rgba8_3d(
    const Hd2dCubeLut3D& lut,
    std::vector<std::uint8_t>& out_rgba,
    std::string* error_out) {
    if (!lut.is_valid()) {
        set_err(error_out, "Invalid Hd2dCubeLut3D cannot be packed to 3D RGBA8 texture");
        return false;
    }
    std::vector<std::uint8_t> packed;
    packed.resize(lut.entries.size() * 4u);
    for (std::size_t i = 0u; i < lut.entries.size(); ++i) {
        const Hd2dCubeLutRgb& e = lut.entries[i];
        packed[i * 4u + 0u] = float_to_u8(e.r);
        packed[i * 4u + 1u] = float_to_u8(e.g);
        packed[i * 4u + 2u] = float_to_u8(e.b);
        packed[i * 4u + 3u] = 255u;
    }
    out_rgba.swap(packed);
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

// ---------------------------------------------------------------------------
// Hd2dGlPostprocessPass
// ---------------------------------------------------------------------------

Hd2dGlPostprocessPass::Hd2dGlPostprocessPass() {
    std::string diag;
    if (probe_current_hd2d_gl33_dispatch(gl_, diag)) {
        status_.gl_context_available = true;
        status_.using_cpu_fallback = false;
        status_.diagnostic = std::move(diag);
    } else {
        status_.gl_context_available = false;
        status_.using_cpu_fallback = true;
        status_.diagnostic = std::move(diag);
    }
}

Hd2dGlPostprocessPass::Hd2dGlPostprocessPass(const Hd2dGl33Dispatch& custom_dispatch)
    : gl_(custom_dispatch), has_custom_dispatch_(true) {
    if (!gl_.is_complete()) {
        activate_cpu_fallback("Incomplete custom GL 3.3 dispatch table; CPU fallback active");
        return;
    }
    const char* ver = reinterpret_cast<const char*>(gl_.glGetString(kGlVersionEnum));
    int major = 0;
    int minor = 0;
    if (!parse_gl_major_minor(ver, major, minor) || major < 3 || (major == 3 && minor < 3)) {
        activate_cpu_fallback("Custom GL dispatch reports version < 3.3; CPU fallback active");
        return;
    }
    status_.gl_context_available = true;
    status_.using_cpu_fallback = false;
    status_.diagnostic = std::string("OpenGL ") + (ver != nullptr ? ver : "3.3") + " Core active";
}

Hd2dGlPostprocessPass::~Hd2dGlPostprocessPass() {
    shutdown();
}

void Hd2dGlPostprocessPass::activate_cpu_fallback(std::string_view reason) noexcept {
    release_gl_resources();
    status_.gl_context_available = false;
    status_.using_cpu_fallback = true;
    status_.using_custom_shader = false;
    status_.diagnostic = std::string(reason);
}

void Hd2dGlPostprocessPass::release_gl_resources() noexcept {
    if (!gl_.is_complete()) {
        builtin_program_ = 0u;
        custom_program_ = 0u;
        quad_vao_ = 0u;
        quad_vbo_ = 0u;
        scene_tex_ = 0u;
        depth_tex_ = 0u;
        lut_tex_ = 0u;
        output_tex_ = 0u;
        output_fbo_ = 0u;
        builtin_locs_ = CachedUniformLocations{};
        custom_locs_ = CachedUniformLocations{};
        return;
    }
    gl_.glBindFramebuffer(kGlFramebuffer, 0u);
    if (builtin_program_ != 0u) {
        gl_.glDeleteProgram(builtin_program_);
        builtin_program_ = 0u;
    }
    if (custom_program_ != 0u) {
        gl_.glDeleteProgram(custom_program_);
        custom_program_ = 0u;
    }
    if (quad_vbo_ != 0u) {
        gl_.glDeleteBuffers(1, &quad_vbo_);
        quad_vbo_ = 0u;
    }
    if (quad_vao_ != 0u) {
        gl_.glDeleteVertexArrays(1, &quad_vao_);
        quad_vao_ = 0u;
    }
    if (scene_tex_ != 0u) {
        gl_.glDeleteTextures(1, &scene_tex_);
        scene_tex_ = 0u;
    }
    if (depth_tex_ != 0u) {
        gl_.glDeleteTextures(1, &depth_tex_);
        depth_tex_ = 0u;
    }
    if (lut_tex_ != 0u) {
        gl_.glDeleteTextures(1, &lut_tex_);
        lut_tex_ = 0u;
    }
    if (output_tex_ != 0u) {
        gl_.glDeleteTextures(1, &output_tex_);
        output_tex_ = 0u;
    }
    if (output_fbo_ != 0u) {
        gl_.glDeleteFramebuffers(1, &output_fbo_);
        output_fbo_ = 0u;
    }
    builtin_locs_ = CachedUniformLocations{};
    custom_locs_ = CachedUniformLocations{};
}

bool Hd2dGlPostprocessPass::compile_program(
    const std::string& vs_src,
    const std::string& fs_src,
    unsigned int& out_program) noexcept {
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
    out_program = prog;
    return true;
}

void Hd2dGlPostprocessPass::cache_uniform_locations(
    unsigned int program,
    CachedUniformLocations& out_locs) noexcept {
    out_locs = CachedUniformLocations{};
    if (program == 0u || gl_.glGetUniformLocation == nullptr) {
        return;
    }
    out_locs.scene_tex = gl_.glGetUniformLocation(program, "uSceneTex");
    out_locs.depth_tex = gl_.glGetUniformLocation(program, "uDepthTex");
    out_locs.lut_tex = gl_.glGetUniformLocation(program, "uLutTex");
    out_locs.resolution = gl_.glGetUniformLocation(program, "uResolution");
    out_locs.texel_size = gl_.glGetUniformLocation(program, "uTexelSize");
    out_locs.dof_enabled = gl_.glGetUniformLocation(program, "uDofEnabled");
    out_locs.focal_distance = gl_.glGetUniformLocation(program, "uFocalDistance");
    out_locs.aperture_blur = gl_.glGetUniformLocation(program, "uApertureBlur");
    out_locs.near_falloff = gl_.glGetUniformLocation(program, "uNearFalloff");
    out_locs.far_falloff = gl_.glGetUniformLocation(program, "uFarFalloff");
    out_locs.bloom_threshold = gl_.glGetUniformLocation(program, "uBloomThreshold");
    out_locs.bloom_intensity = gl_.glGetUniformLocation(program, "uBloomIntensity");
    out_locs.rim_light_strength = gl_.glGetUniformLocation(program, "uRimLightStrength");
    out_locs.floodlight_intensity = gl_.glGetUniformLocation(program, "uFloodlightIntensity");
    out_locs.ambient = gl_.glGetUniformLocation(program, "uAmbient");
    out_locs.contrast = gl_.glGetUniformLocation(program, "uContrast");
    out_locs.saturation = gl_.glGetUniformLocation(program, "uSaturation");
    out_locs.warmth = gl_.glGetUniformLocation(program, "uWarmth");
    out_locs.lut_intensity = gl_.glGetUniformLocation(program, "uLutIntensity");
    out_locs.lut_size = gl_.glGetUniformLocation(program, "uLutSize");
    out_locs.lut_domain_min = gl_.glGetUniformLocation(program, "uLutDomainMin");
    out_locs.lut_domain_max = gl_.glGetUniformLocation(program, "uLutDomainMax");
    out_locs.compare_mode = gl_.glGetUniformLocation(program, "uCompareMode");
    out_locs.split_ratio = gl_.glGetUniformLocation(program, "uSplitRatio");
    out_locs.show_pixel_grid = gl_.glGetUniformLocation(program, "uShowPixelGrid");
}

void Hd2dGlPostprocessPass::upload_uniforms(
    const CachedUniformLocations& locs,
    const Hd2dGlPostprocessUniforms& u) noexcept {
    if (locs.scene_tex >= 0) {
        gl_.glUniform1i(locs.scene_tex, 0);
    }
    if (locs.depth_tex >= 0) {
        gl_.glUniform1i(locs.depth_tex, 1);
    }
    if (locs.lut_tex >= 0) {
        gl_.glUniform1i(locs.lut_tex, 2);
    }
    if (locs.resolution >= 0) {
        gl_.glUniform2f(locs.resolution, u.width, u.height);
    }
    if (locs.texel_size >= 0) {
        gl_.glUniform2f(locs.texel_size, u.texel_size_x, u.texel_size_y);
    }
    if (locs.dof_enabled >= 0) {
        gl_.glUniform1i(locs.dof_enabled, u.dof_enabled);
    }
    if (locs.focal_distance >= 0) {
        gl_.glUniform1f(locs.focal_distance, u.focal_distance);
    }
    if (locs.aperture_blur >= 0) {
        gl_.glUniform1f(locs.aperture_blur, u.aperture_blur);
    }
    if (locs.near_falloff >= 0) {
        gl_.glUniform1f(locs.near_falloff, u.near_falloff);
    }
    if (locs.far_falloff >= 0) {
        gl_.glUniform1f(locs.far_falloff, u.far_falloff);
    }
    if (locs.bloom_threshold >= 0) {
        gl_.glUniform1f(locs.bloom_threshold, u.bloom_threshold);
    }
    if (locs.bloom_intensity >= 0) {
        gl_.glUniform1f(locs.bloom_intensity, u.bloom_intensity);
    }
    if (locs.rim_light_strength >= 0) {
        gl_.glUniform1f(locs.rim_light_strength, u.rim_light_strength);
    }
    if (locs.floodlight_intensity >= 0) {
        gl_.glUniform1f(locs.floodlight_intensity, u.floodlight_intensity);
    }
    if (locs.ambient >= 0) {
        gl_.glUniform3f(locs.ambient, u.ambient_r, u.ambient_g, u.ambient_b);
    }
    if (locs.contrast >= 0) {
        gl_.glUniform1f(locs.contrast, u.contrast);
    }
    if (locs.saturation >= 0) {
        gl_.glUniform1f(locs.saturation, u.saturation);
    }
    if (locs.warmth >= 0) {
        gl_.glUniform1f(locs.warmth, u.warmth);
    }
    if (locs.lut_intensity >= 0) {
        gl_.glUniform1f(locs.lut_intensity, u.lut_intensity);
    }
    if (locs.lut_size >= 0) {
        gl_.glUniform1f(locs.lut_size, u.lut_size);
    }
    if (locs.lut_domain_min >= 0) {
        gl_.glUniform3f(locs.lut_domain_min, u.lut_domain_min_r, u.lut_domain_min_g, u.lut_domain_min_b);
    }
    if (locs.lut_domain_max >= 0) {
        gl_.glUniform3f(locs.lut_domain_max, u.lut_domain_max_r, u.lut_domain_max_g, u.lut_domain_max_b);
    }
    if (locs.compare_mode >= 0) {
        gl_.glUniform1i(locs.compare_mode, u.compare_mode);
    }
    if (locs.split_ratio >= 0) {
        gl_.glUniform1f(locs.split_ratio, u.split_ratio);
    }
    if (locs.show_pixel_grid >= 0) {
        gl_.glUniform1i(locs.show_pixel_grid, u.show_pixel_grid);
    }
}

void Hd2dGlPostprocessPass::upload_lut_texture_3d(
    std::uint32_t dim,
    const std::uint8_t* rgba8_bytes) noexcept {
    if (lut_tex_ == 0u || !gl_.is_complete() || dim < 2u || rgba8_bytes == nullptr) {
        return;
    }
    gl_.glActiveTexture(kGlTexture2);
    gl_.glBindTexture(kGlTexture3D, lut_tex_);
    gl_.glTexParameteri(kGlTexture3D, kGlTextureMinFilter, static_cast<int>(kGlLinear));
    gl_.glTexParameteri(kGlTexture3D, kGlTextureMagFilter, static_cast<int>(kGlLinear));
    gl_.glTexParameteri(kGlTexture3D, kGlTextureWrapS, static_cast<int>(kGlClampToEdge));
    gl_.glTexParameteri(kGlTexture3D, kGlTextureWrapT, static_cast<int>(kGlClampToEdge));
    gl_.glTexParameteri(kGlTexture3D, kGlTextureWrapR, static_cast<int>(kGlClampToEdge));
    const int s = static_cast<int>(dim);
    gl_.glTexImage3D(
        kGlTexture3D, 0, static_cast<int>(kGlRgba8),
        s, s, s, 0, kGlRgba, kGlUnsignedByte, rgba8_bytes);
}

bool Hd2dGlPostprocessPass::initialize(
    std::uint32_t width,
    std::uint32_t height,
    std::string* error_out) {
    if (width == 0u || height == 0u || width > kHd2dGlMaxWidth || height > kHd2dGlMaxHeight) {
        set_err(error_out, "Invalid postprocess dimensions (must be 1..4096)");
        return false;
    }

    const std::size_t pixel_count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    default_depth_.assign(pixel_count, 0.5f);
    status_.width = width;
    status_.height = height;
    status_.initialized = true;

    if (status_.using_cpu_fallback || !gl_.is_complete()) {
        if (error_out != nullptr) {
            error_out->clear();
        }
        return true;
    }

    if (builtin_program_ == 0u) {
        unsigned int prog = 0u;
        if (!compile_program(
                emit_hd2d_gl33_postprocess_vertex_shader(),
                emit_hd2d_gl33_postprocess_fragment_shader(),
                prog)) {
            activate_cpu_fallback("GLSL 3.30 postprocess compilation failed; CPU fallback active");
            if (error_out != nullptr) {
                error_out->clear();
            }
            return true;
        }
        builtin_program_ = prog;
        cache_uniform_locations(builtin_program_, builtin_locs_);
    }

    if (quad_vao_ == 0u) {
        gl_.glGenVertexArrays(1, &quad_vao_);
        gl_.glGenBuffers(1, &quad_vbo_);
        gl_.glGenTextures(1, &scene_tex_);
        gl_.glGenTextures(1, &depth_tex_);
        gl_.glGenTextures(1, &lut_tex_);
        gl_.glGenTextures(1, &output_tex_);
        gl_.glGenFramebuffers(1, &output_fbo_);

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
        gl_.glBindVertexArray(0u);
    }

    const int iw = static_cast<int>(width);
    const int ih = static_cast<int>(height);

    auto configure_tex2d = [&](unsigned int tex, int internal_fmt, unsigned int fmt, unsigned int type) {
        gl_.glBindTexture(kGlTexture2D, tex);
        gl_.glTexParameteri(kGlTexture2D, kGlTextureMinFilter, static_cast<int>(kGlNearest));
        gl_.glTexParameteri(kGlTexture2D, kGlTextureMagFilter, static_cast<int>(kGlNearest));
        gl_.glTexParameteri(kGlTexture2D, kGlTextureWrapS, static_cast<int>(kGlClampToEdge));
        gl_.glTexParameteri(kGlTexture2D, kGlTextureWrapT, static_cast<int>(kGlClampToEdge));
        gl_.glTexImage2D(kGlTexture2D, 0, internal_fmt, iw, ih, 0, fmt, type, nullptr);
    };

    gl_.glActiveTexture(kGlTexture0);
    configure_tex2d(scene_tex_, static_cast<int>(kGlRgba8), kGlRgba, kGlUnsignedByte);
    gl_.glActiveTexture(kGlTexture1);
    configure_tex2d(depth_tex_, static_cast<int>(kGlR32F), kGlRed, kGlFloat);
    configure_tex2d(output_tex_, static_cast<int>(kGlRgba8), kGlRgba, kGlUnsignedByte);

    if (has_lut_ && lut_.is_valid() && !lut_upload_rgba8_.empty()) {
        upload_lut_texture_3d(lut_.size, lut_upload_rgba8_.data());
    } else {
        static constexpr std::array<std::uint8_t, 32> kIdentity2x2x2 = {
              0u,   0u,   0u, 255u,   255u,   0u,   0u, 255u,
              0u, 255u,   0u, 255u,   255u, 255u,   0u, 255u,
              0u,   0u, 255u, 255u,   255u,   0u, 255u, 255u,
              0u, 255u, 255u, 255u,   255u, 255u, 255u, 255u
        };
        upload_lut_texture_3d(2u, kIdentity2x2x2.data());
    }

    gl_.glBindFramebuffer(kGlFramebuffer, output_fbo_);
    gl_.glFramebufferTexture2D(kGlFramebuffer, kGlColorAttachment0, kGlTexture2D, output_tex_, 0);
    const unsigned int fbo_status = gl_.glCheckFramebufferStatus(kGlFramebuffer);
    gl_.glBindFramebuffer(kGlFramebuffer, 0u);

    if (fbo_status != kGlFramebufferComplete) {
        activate_cpu_fallback("OpenGL 3.3 FBO incomplete; CPU fallback active");
        if (error_out != nullptr) {
            error_out->clear();
        }
        return true;
    }

    status_.last_gl_error = gl_.glGetError();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

void Hd2dGlPostprocessPass::shutdown() noexcept {
    release_gl_resources();
    status_.initialized = false;
    status_.width = 0u;
    status_.height = 0u;
    default_depth_.clear();
}

bool Hd2dGlPostprocessPass::set_lut(const Hd2dCubeLut3D* lut, std::string* error_out) {
    if (lut == nullptr) {
        has_lut_ = false;
        lut_ = Hd2dCubeLut3D{};
        lut_upload_rgba8_.clear();
        status_.lut_bound = false;
        status_.lut_size = 0u;
        if (!status_.using_cpu_fallback && status_.initialized && lut_tex_ != 0u) {
            static constexpr std::array<std::uint8_t, 32> kIdentity2x2x2 = {
                  0u,   0u,   0u, 255u,   255u,   0u,   0u, 255u,
                  0u, 255u,   0u, 255u,   255u, 255u,   0u, 255u,
                  0u,   0u, 255u, 255u,   255u,   0u, 255u, 255u,
                  0u, 255u, 255u, 255u,   255u, 255u, 255u, 255u
            };
            upload_lut_texture_3d(2u, kIdentity2x2x2.data());
        }
        if (error_out != nullptr) {
            error_out->clear();
        }
        return true;
    }

    std::vector<std::uint8_t> packed;
    if (!pack_hd2d_cube_lut_rgba8_3d(*lut, packed, error_out)) {
        return false;
    }

    lut_ = *lut;
    lut_upload_rgba8_ = std::move(packed);
    has_lut_ = true;
    status_.lut_bound = true;
    status_.lut_size = lut_.size;

    if (!status_.using_cpu_fallback && status_.initialized && lut_tex_ != 0u) {
        upload_lut_texture_3d(lut_.size, lut_upload_rgba8_.data());
        status_.last_gl_error = gl_.glGetError();
    }
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dGlPostprocessPass::set_custom_fragment_shader(
    std::string_view fs_source,
    std::string* error_out) {
    if (!validate_hd2d_gl33_fragment_shader_source(fs_source, false, error_out)) {
        ++status_.shader_rollbacks;
        return false;
    }
    if (status_.using_cpu_fallback || !gl_.is_complete()) {
        ++status_.shader_rollbacks;
        set_err(error_out, "Custom GLSL shader compilation requires an active OpenGL 3.3 Core context");
        return false;
    }

    unsigned int new_prog = 0u;
    if (!compile_program(
            emit_hd2d_gl33_postprocess_vertex_shader(),
            std::string(fs_source),
            new_prog)) {
        ++status_.shader_rollbacks;
        set_err(error_out, "Custom GLSL 3.30 fragment shader failed to compile; preserved prior shader");
        return false;
    }

    if (custom_program_ != 0u) {
        gl_.glDeleteProgram(custom_program_);
    }
    custom_program_ = new_prog;
    cache_uniform_locations(custom_program_, custom_locs_);
    status_.using_custom_shader = true;
    status_.last_gl_error = gl_.glGetError();
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

void Hd2dGlPostprocessPass::clear_custom_fragment_shader() noexcept {
    status_.using_custom_shader = false;
    custom_locs_ = CachedUniformLocations{};
    if (custom_program_ != 0u && gl_.is_complete()) {
        gl_.glDeleteProgram(custom_program_);
    }
    custom_program_ = 0u;
}

bool Hd2dGlPostprocessPass::execute(
    const std::uint8_t* scene_rgba,
    std::size_t scene_rgba_bytes,
    const float* depth_r32f,
    std::size_t depth_float_count,
    const Hd2dToyboxLookSpec& spec,
    Hd2dToyboxCompareMode compare_mode,
    float split_ratio,
    std::uint8_t* out_rgba,
    std::size_t out_rgba_bytes,
    std::string* error_out) {
    if (!status_.initialized || status_.width == 0u || status_.height == 0u) {
        set_err(error_out, "Hd2dGlPostprocessPass is not initialized");
        return false;
    }
    const std::size_t pixel_count =
        static_cast<std::size_t>(status_.width) * static_cast<std::size_t>(status_.height);
    const std::size_t expected_rgba_bytes = pixel_count * 4u;
    if (scene_rgba == nullptr || scene_rgba_bytes < expected_rgba_bytes) {
        set_err(error_out, "Invalid scene_rgba input buffer");
        return false;
    }
    if (out_rgba == nullptr || out_rgba_bytes < expected_rgba_bytes) {
        set_err(error_out, "Invalid out_rgba output buffer");
        return false;
    }
    if (depth_r32f == nullptr) {
        if (depth_float_count != 0u) {
            set_err(error_out, "Null depth buffer with non-zero depth_float_count");
            return false;
        }
    } else if (depth_float_count < pixel_count) {
        set_err(error_out, "Depth buffer smaller than width * height");
        return false;
    }

    if (status_.using_cpu_fallback || !gl_.is_complete() || builtin_program_ == 0u) {
        return execute_cpu_reference(
            scene_rgba, scene_rgba_bytes,
            depth_r32f, depth_float_count,
            spec, compare_mode, split_ratio,
            out_rgba, out_rgba_bytes,
            error_out);
    }

    const Hd2dCubeLut3D* active_lut = (has_lut_ && lut_.is_valid()) ? &lut_ : nullptr;
    const Hd2dGlPostprocessUniforms u = pack_hd2d_gl_postprocess_uniforms(
        spec, status_.width, status_.height, compare_mode, split_ratio, active_lut);
    last_uniforms_ = u;

    const float* depth_ptr = (depth_r32f != nullptr) ? depth_r32f : default_depth_.data();
    const int iw = static_cast<int>(status_.width);
    const int ih = static_cast<int>(status_.height);

    gl_.glActiveTexture(kGlTexture0);
    gl_.glBindTexture(kGlTexture2D, scene_tex_);
    gl_.glTexSubImage2D(kGlTexture2D, 0, 0, 0, iw, ih, kGlRgba, kGlUnsignedByte, scene_rgba);

    gl_.glActiveTexture(kGlTexture1);
    gl_.glBindTexture(kGlTexture2D, depth_tex_);
    gl_.glTexSubImage2D(kGlTexture2D, 0, 0, 0, iw, ih, kGlRed, kGlFloat, depth_ptr);

    gl_.glActiveTexture(kGlTexture2);
    gl_.glBindTexture(kGlTexture3D, lut_tex_);

    gl_.glBindFramebuffer(kGlFramebuffer, output_fbo_);
    gl_.glViewport(0, 0, iw, ih);
    gl_.glDisable(kGlBlend);
    gl_.glDisable(kGlDepthTest);
    gl_.glBindVertexArray(quad_vao_);

    const bool use_custom = status_.using_custom_shader && custom_program_ != 0u;
    const unsigned int active_prog = use_custom ? custom_program_ : builtin_program_;
    const CachedUniformLocations& active_locs = use_custom ? custom_locs_ : builtin_locs_;
    gl_.glUseProgram(active_prog);
    upload_uniforms(active_locs, u);

    gl_.glDrawArrays(kGlTriangles, 0, 6);
    gl_.glReadPixels(0, 0, iw, ih, kGlRgba, kGlUnsignedByte, out_rgba);
    gl_.glBindFramebuffer(kGlFramebuffer, 0u);
    gl_.glBindVertexArray(0u);

    status_.last_gl_error = gl_.glGetError();
    if (status_.last_gl_error != 0u) {
        set_err(error_out, "OpenGL error during HD-2D postprocess pass");
        return false;
    }

    ++status_.gl_executions;
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

bool Hd2dGlPostprocessPass::execute_cpu_reference(
    const std::uint8_t* scene_rgba,
    std::size_t scene_rgba_bytes,
    const float* depth_r32f,
    std::size_t depth_float_count,
    const Hd2dToyboxLookSpec& spec,
    Hd2dToyboxCompareMode compare_mode,
    float split_ratio,
    std::uint8_t* out_rgba,
    std::size_t out_rgba_bytes,
    std::string* error_out) {
    if (!status_.initialized || status_.width == 0u || status_.height == 0u) {
        set_err(error_out, "Hd2dGlPostprocessPass is not initialized");
        return false;
    }
    const std::uint32_t w = status_.width;
    const std::uint32_t h = status_.height;
    const std::size_t pixel_count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    const std::size_t expected_rgba_bytes = pixel_count * 4u;
    if (scene_rgba == nullptr || scene_rgba_bytes < expected_rgba_bytes) {
        set_err(error_out, "Invalid scene_rgba input buffer");
        return false;
    }
    if (out_rgba == nullptr || out_rgba_bytes < expected_rgba_bytes) {
        set_err(error_out, "Invalid out_rgba output buffer");
        return false;
    }
    if (depth_r32f == nullptr) {
        if (depth_float_count != 0u) {
            set_err(error_out, "Null depth buffer with non-zero depth_float_count");
            return false;
        }
    } else if (depth_float_count < pixel_count) {
        set_err(error_out, "Depth buffer smaller than width * height");
        return false;
    }

    const Hd2dCubeLut3D* active_lut = (has_lut_ && lut_.is_valid()) ? &lut_ : nullptr;
    const Hd2dGlPostprocessUniforms u = pack_hd2d_gl_postprocess_uniforms(
        spec, w, h, compare_mode, split_ratio, active_lut);
    last_uniforms_ = u;

    if (u.compare_mode == static_cast<std::int32_t>(Hd2dToyboxCompareMode::classic_original)) {
        if (out_rgba != scene_rgba) {
            std::memcpy(out_rgba, scene_rgba, expected_rgba_bytes);
        }
        ++status_.cpu_executions;
        if (error_out != nullptr) {
            error_out->clear();
        }
        return true;
    }

    const float* depth_ptr = (depth_r32f != nullptr) ? depth_r32f : default_depth_.data();
    const int split_x = static_cast<int>(std::floor(clamp01(u.split_ratio) * u.width + 0.5f));
    constexpr float kInv255 = 1.0f / 255.0f;

    for (std::uint32_t y = 0u; y < h; ++y) {
        const int iy = static_cast<int>(y);
        for (std::uint32_t x = 0u; x < w; ++x) {
            const int ix = static_cast<int>(x);
            const std::size_t di = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                   static_cast<std::size_t>(x);
            const std::size_t pi = di * 4u;
            const std::uint8_t base_r_u8 = scene_rgba[pi + 0u];
            const std::uint8_t base_g_u8 = scene_rgba[pi + 1u];
            const std::uint8_t base_b_u8 = scene_rgba[pi + 2u];
            const std::uint8_t base_a_u8 = scene_rgba[pi + 3u];

            if (u.compare_mode == static_cast<std::int32_t>(Hd2dToyboxCompareMode::split_wipe)) {
                if (ix + 1 >= split_x && ix <= split_x + 1) {
                    out_rgba[pi + 0u] = 250u;
                    out_rgba[pi + 1u] = 250u;
                    out_rgba[pi + 2u] = 250u;
                    out_rgba[pi + 3u] = base_a_u8;
                    continue;
                }
                if (ix < split_x) {
                    out_rgba[pi + 0u] = base_r_u8;
                    out_rgba[pi + 1u] = base_g_u8;
                    out_rgba[pi + 2u] = base_b_u8;
                    out_rgba[pi + 3u] = base_a_u8;
                    continue;
                }
            }

            float r = static_cast<float>(base_r_u8) * kInv255;
            float g = static_cast<float>(base_g_u8) * kInv255;
            float b = static_cast<float>(base_b_u8) * kInv255;
            const float depth = clamp01(depth_ptr[di]);

            if (u.dof_enabled != 0 && u.aperture_blur > 0.01f) {
                const float dist = depth - u.focal_distance;
                const float norm_coc = (dist < 0.0f)
                    ? clamp01((-dist) / std::max(u.near_falloff, 0.001f))
                    : clamp01(dist / std::max(u.far_falloff, 0.001f));
                const float coc = norm_coc * clamp01(u.aperture_blur);
                if (coc >= 0.05f) {
                    const int step_px = std::max(1, static_cast<int>(std::floor(coc * 3.0f + 0.5f)));
                    float acc_r = 0.0f;
                    float acc_g = 0.0f;
                    float acc_b = 0.0f;
                    for (int oy = -2; oy <= 2; ++oy) {
                        for (int ox = -2; ox <= 2; ++ox) {
                            float tr = 0.0f;
                            float tg = 0.0f;
                            float tb = 0.0f;
                            read_pixel_rgb01(scene_rgba, w, h, ix + ox * step_px, iy + oy * step_px, tr, tg, tb);
                            acc_r += tr;
                            acc_g += tg;
                            acc_b += tb;
                        }
                    }
                    acc_r *= 0.04f;
                    acc_g *= 0.04f;
                    acc_b *= 0.04f;
                    r = r + (acc_r - r) * coc;
                    g = g + (acc_g - g) * coc;
                    b = b + (acc_b - b) * coc;
                }
            }

            if (u.rim_light_strength > 0.01f) {
                const float dL = read_depth01(depth_ptr, w, h, ix - 1, iy);
                const float dR = read_depth01(depth_ptr, w, h, ix + 1, iy);
                const float dU = read_depth01(depth_ptr, w, h, ix, iy - 1);
                const float dD = read_depth01(depth_ptr, w, h, ix, iy + 1);
                const float max_neighbor = std::max(std::max(dL, dR), std::max(dU, dD));
                const float edge = clamp01((max_neighbor - depth - 0.04f) * 6.0f);
                if (edge > 0.0001f) {
                    const float rim_r = 0.85f + std::max(0.0f, u.warmth) * 0.25f;
                    const float rim_g = 0.90f;
                    const float rim_b = 0.95f - std::max(0.0f, u.warmth) * 0.25f;
                    const float k = edge * u.rim_light_strength * 0.28f;
                    r = clamp01(r + rim_r * k);
                    g = clamp01(g + rim_g * k);
                    b = clamp01(b + rim_b * k);
                }
            }

            if (u.bloom_intensity > 0.01f) {
                float sr = 0.0f, sg = 0.0f, sb = 0.0f;
                eval_bloom_tap_rgb(r, g, b, u.bloom_threshold, sr, sg, sb);
                auto tap_bloom = [&](int tx, int ty, float& br, float& bg, float& bb) noexcept {
                    float pr = 0.0f, pg = 0.0f, pb = 0.0f;
                    read_pixel_rgb01(scene_rgba, w, h, tx, ty, pr, pg, pb);
                    eval_bloom_tap_rgb(pr, pg, pb, u.bloom_threshold, br, bg, bb);
                };
                float lr = 0.0f, lg = 0.0f, lb = 0.0f;
                float rr = 0.0f, rg = 0.0f, rb = 0.0f;
                float ur = 0.0f, ug = 0.0f, ub = 0.0f;
                float dr = 0.0f, dg = 0.0f, db = 0.0f;
                tap_bloom(ix - 2, iy, lr, lg, lb);
                tap_bloom(ix + 2, iy, rr, rg, rb);
                tap_bloom(ix, iy - 2, ur, ug, ub);
                tap_bloom(ix, iy + 2, dr, dg, db);
                const float hr = 0.25f * (lr + rr + ur + dr);
                const float hg = 0.25f * (lg + rg + ug + dg);
                const float hb = 0.25f * (lb + rb + ub + db);
                r = clamp01(r + (sr * 0.45f + hr * 0.35f) * u.bloom_intensity);
                g = clamp01(g + (sg * 0.45f + hg * 0.35f) * u.bloom_intensity);
                b = clamp01(b + (sb * 0.45f + hb * 0.35f) * u.bloom_intensity);
            }

            const float flood_boost = 1.0f + clampf(u.floodlight_intensity, 0.0f, 2.0f) * 0.04f;
            r = clamp01(r * clampf(u.ambient_r, 0.0f, 2.0f) * flood_boost);
            g = clamp01(g * clampf(u.ambient_g, 0.0f, 2.0f) * flood_boost);
            b = clamp01(b * clampf(u.ambient_b, 0.0f, 2.0f) * flood_boost);

            r = clamp01((r - 0.5f) * u.contrast + 0.5f);
            g = clamp01((g - 0.5f) * u.contrast + 0.5f);
            b = clamp01((b - 0.5f) * u.contrast + 0.5f);

            const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            r = luma + (r - luma) * u.saturation + u.warmth * 0.08f;
            g = luma + (g - luma) * u.saturation + u.warmth * 0.02f;
            b = luma + (b - luma) * u.saturation - u.warmth * 0.08f;
            r = clamp01(r);
            g = clamp01(g);
            b = clamp01(b);

            if (active_lut != nullptr && u.lut_intensity > 0.001f && u.lut_size >= 2.0f) {
                const Hd2dCubeLutRgb graded = active_lut->sample_trilinear(r, g, b);
                const float blend = clamp01(u.lut_intensity);
                r = r + (clamp01(graded.r) - r) * blend;
                g = g + (clamp01(graded.g) - g) * blend;
                b = b + (clamp01(graded.b) - b) * blend;
            }

            if (u.show_pixel_grid != 0) {
                const bool gx = (x % 3u) == 0u;
                const bool gy = (y % 3u) == 0u;
                if (gx || gy) {
                    const float atten = (gx && gy) ? 0.80f : 0.88f;
                    r *= atten;
                    g *= atten;
                    b *= atten;
                }
            }

            out_rgba[pi + 0u] = float_to_u8(r);
            out_rgba[pi + 1u] = float_to_u8(g);
            out_rgba[pi + 2u] = float_to_u8(b);
            out_rgba[pi + 3u] = base_a_u8;
        }
    }

    ++status_.cpu_executions;
    if (error_out != nullptr) {
        error_out->clear();
    }
    return true;
}

std::string run_hd2d_gl_postprocess_self_check_json() {
    std::string err;
    const std::string vs = emit_hd2d_gl33_postprocess_vertex_shader();
    const std::string fs = emit_hd2d_gl33_postprocess_fragment_shader();
    const bool validator_ok =
        validate_hd2d_gl33_vertex_shader_source(vs, &err) &&
        validate_hd2d_gl33_fragment_shader_source(fs, true, &err);

    const auto lut = make_synthetic_test_cube_lut(9u);
    std::vector<std::uint8_t> lut_rgba;
    const bool lut_pack_ok = pack_hd2d_cube_lut_rgba8_3d(lut, lut_rgba, &err) &&
                             lut_rgba.size() == lut.entries.size() * 4u;

    Hd2dGlOffscreenContext gl_ctx;
    std::string ctx_diag;
    const bool gl_available = gl_ctx.create(&ctx_diag);

    auto pass = std::make_unique<Hd2dGlPostprocessPass>();
    const std::uint32_t w = 64u;
    const std::uint32_t h = 48u;
    bool exec_ok = pass->initialize(w, h, &err) && pass->set_lut(&lut, &err);

    const std::size_t px_count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<std::uint8_t> scene(px_count * 4u, 0u);
    std::vector<float> depth(px_count, 0.85f);
    for (std::uint32_t y = 0u; y < h; ++y) {
        for (std::uint32_t x = 0u; x < w; ++x) {
            const std::size_t di = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                                   static_cast<std::size_t>(x);
            const std::size_t pi = di * 4u;
            const bool fg = (x >= 20u && x < 44u && y >= 14u && y < 34u);
            scene[pi + 0u] = fg ? 240u : 40u;
            scene[pi + 1u] = fg ? 220u : 120u;
            scene[pi + 2u] = fg ? 180u : 52u;
            scene[pi + 3u] = 255u;
            depth[di] = fg ? 0.50f : 0.88f;
        }
    }

    const Hd2dToyboxLookSpec look = make_preset_hd2d_toybox_look(Hd2dToyboxWeatherMood::golden_sunset);
    std::vector<std::uint8_t> out_exec(px_count * 4u, 0u);
    std::vector<std::uint8_t> out_cpu(px_count * 4u, 0u);
    exec_ok = exec_ok &&
              pass->execute(scene.data(), scene.size(), depth.data(), depth.size(),
                  look, Hd2dToyboxCompareMode::split_wipe, 0.45f,
                  out_exec.data(), out_exec.size(), &err) &&
              pass->execute_cpu_reference(scene.data(), scene.size(), depth.data(), depth.size(),
                  look, Hd2dToyboxCompareMode::split_wipe, 0.45f,
                  out_cpu.data(), out_cpu.size(), &err);

    int max_diff = 0;
    for (std::size_t i = 0u; i < out_exec.size(); ++i) {
        const int d = std::abs(static_cast<int>(out_exec[i]) - static_cast<int>(out_cpu[i]));
        if (d > max_diff) {
            max_diff = d;
        }
    }
    const bool parity_ok = exec_ok && (max_diff <= 2);
    const std::uint64_t digest = fnv_bytes(kFnvOffset, out_exec.data(), out_exec.size());

    static constexpr char kHex[] = "0123456789abcdef";
    std::string hex = "0x";
    for (int b = 15; b >= 0; --b) {
        hex.push_back(kHex[(digest >> (b * 4)) & 0xFu]);
    }
    const bool all_ok = validator_ok && lut_pack_ok && parity_ok;

    std::string out;
    out.reserve(320u);
    out += "{\"schema\":\"captain.hd2d.gl_postprocess_self_check.v1\",\"all_checks_passed\":";
    out += (all_ok ? "true" : "false");
    out += ",\"gl_context_available\":";
    out += (gl_available ? "true" : "false");
    out += ",\"validator_ok\":";
    out += (validator_ok ? "true" : "false");
    out += ",\"lut_pack_ok\":";
    out += (lut_pack_ok ? "true" : "false");
    out += ",\"cpu_parity_ok\":";
    out += (parity_ok ? "true" : "false");
    out += ",\"max_channel_diff\":";
    out += std::to_string(max_diff);
    out += ",\"digest\":\"";
    out += hex;
    out += "\"}";
    return out;
}

} // namespace captain
