#pragma once

#include <algorithm>
#include <stdexcept>
#include <string_view>

namespace captain {
struct MatchDisplaySize {
    int width;
    int height;
};

enum class MatchDisplayAspect { standard, wide };

template<class Char>
MatchDisplayAspect parse_match_display_aspect(std::basic_string_view<Char> value) {
    if (value.size() == 3 && value[0] == '4' && value[1] == ':' && value[2] == '3')
        return MatchDisplayAspect::standard;
    if (value.size() == 4 && value[0] == '1' && value[1] == '6' && value[2] == ':' && value[3] == '9')
        return MatchDisplayAspect::wide;
    throw std::invalid_argument("Aspect ratio must be 4:3 or 16:9");
}

// Keep the original drawing canvas and add space around it as needed.
inline MatchDisplaySize frame_match_display(MatchDisplaySize canvas, MatchDisplayAspect aspect) {
    const int columns = aspect == MatchDisplayAspect::standard ? 4 : 16;
    const int rows = aspect == MatchDisplayAspect::standard ? 3 : 9;
    const int scale = std::max((canvas.width + columns - 1) / columns,
                               (canvas.height + rows - 1) / rows);
    return {scale * columns, scale * rows};
}

inline MatchDisplaySize fit_match_display(MatchDisplaySize canvas, MatchDisplaySize available) {
    const double scale = std::min({1.0, static_cast<double>(available.width) / canvas.width,
                                         static_cast<double>(available.height) / canvas.height});
    return {std::max(1, static_cast<int>(canvas.width * scale)),
            std::max(1, static_cast<int>(canvas.height * scale))};
}
}
