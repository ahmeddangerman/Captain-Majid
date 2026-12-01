#pragma once

#include <SDL.h>
#include <array>
#include <cctype>
#include <string_view>

namespace captain::sdl_draw {

inline constexpr SDL_Color white{234,240,233,255};

inline std::array<unsigned, 7> glyph(char character) {
    // Simple original placeholder lettering; no game font/art is included.
    static constexpr std::array<std::array<unsigned, 7>, 36> shapes{{
        {{14,17,19,21,25,17,14}}, {{4,12,4,4,4,4,14}}, {{14,17,1,2,4,8,31}},
        {{30,1,1,14,1,1,30}}, {{2,6,10,18,31,2,2}}, {{31,16,16,30,1,1,30}},
        {{14,16,16,30,17,17,14}}, {{31,1,2,4,8,8,8}}, {{14,17,17,14,17,17,14}},
        {{14,17,17,15,1,1,14}}, {{14,17,17,31,17,17,17}}, {{30,17,17,30,17,17,30}},
        {{14,17,16,16,16,17,14}}, {{30,17,17,17,17,17,30}}, {{31,16,16,30,16,16,31}},
        {{31,16,16,30,16,16,16}}, {{14,17,16,23,17,17,15}}, {{17,17,17,31,17,17,17}},
        {{14,4,4,4,4,4,14}}, {{7,2,2,2,2,18,12}}, {{17,18,20,24,20,18,17}},
        {{16,16,16,16,16,16,31}}, {{17,27,21,21,17,17,17}}, {{17,25,25,21,19,19,17}},
        {{14,17,17,17,17,17,14}}, {{30,17,17,30,16,16,16}}, {{14,17,17,17,21,18,13}},
        {{30,17,17,30,20,18,17}}, {{15,16,16,14,1,1,30}}, {{31,4,4,4,4,4,4}},
        {{17,17,17,17,17,17,14}}, {{17,17,17,17,17,10,4}}, {{17,17,17,21,21,27,17}},
        {{17,17,10,4,10,17,17}}, {{17,17,10,4,4,4,4}}, {{31,1,2,4,8,16,31}}
    }};
    const auto c = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
    if (c >= '0' && c <= '9') return shapes[static_cast<unsigned>(c - '0')];
    if (c >= 'A' && c <= 'Z') return shapes[10 + static_cast<unsigned>(c - 'A')];
    switch (c) {
    case '!': return {4,4,4,4,4,0,4};
    case '"': return {10,10,10,0,0,0,0};
    case '#': return {10,10,31,10,31,10,10};
    case '$': return {4,15,20,14,5,30,4};
    case '%': return {24,25,2,4,8,19,3};
    case '&': return {12,18,20,8,21,18,13};
    case '\'': return {4,4,8,0,0,0,0};
    case '(': return {2,4,8,8,8,4,2};
    case ')': return {8,4,2,2,2,4,8};
    case '*': return {0,21,14,31,14,21,0};
    case '+': return {0,4,4,31,4,4,0};
    case ',': return {0,0,0,0,0,4,8};
    case '-': return {0,0,0,31,0,0,0};
    case '.': return {0,0,0,0,0,4,4};
    case '/': return {1,2,2,4,8,8,16};
    case ':': return {0,4,4,0,4,4,0};
    case ';': return {0,4,4,0,4,4,8};
    case '<': return {1,2,4,8,4,2,1};
    case '=': return {0,0,31,0,31,0,0};
    case '>': return {16,8,4,2,4,8,16};
    case '?': return {14,17,1,2,4,0,4};
    case '@': return {14,17,23,21,23,16,14};
    case '[': return {14,8,8,8,8,8,14};
    case '\\': return {16,8,8,4,2,2,1};
    case ']': return {14,2,2,2,2,2,14};
    case '^': return {4,10,17,0,0,0,0};
    case '_': return {0,0,0,0,0,0,31};
    case '\x60': return {8,4,2,0,0,0,0};
    case '{': return {2,4,4,8,4,4,2};
    case '|': return {4,4,4,4,4,4,4};
    case '}': return {8,4,4,2,4,4,8};
    case '~': return {0,0,9,22,0,0,0};
    default: return {};
    }
}
inline void fill(SDL_Renderer* renderer, int x, int y, int width, int height, SDL_Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
    const SDL_Rect rectangle{x, y, width, height};
    SDL_RenderFillRect(renderer, &rectangle);
}
inline void text(SDL_Renderer* renderer, std::string_view value, int x, int y,
          int scale = 2, SDL_Color color = white) {
    for (const char c : value) {
        const auto rows = glyph(c);
        for (int row = 0; row < 7; ++row)
            for (int column = 0; column < 5; ++column)
                if (rows[row] & (1u << (4 - column)))
                    fill(renderer, x + column * scale, y + row * scale, scale, scale, color);
        x += 6 * scale;
    }
}
}
