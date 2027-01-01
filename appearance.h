#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace appearance {
inline constexpr int maxTransparency = 80;

constexpr int percent(std::wstring_view raw, int fallback, int maximum = 100) {
    if (raw.empty() || raw.size() > 3)
        return fallback;
    int n = 0;
    for (auto ch : raw) {
        if (ch < L'0' || ch > L'9')
            return fallback;
        n = n * 10 + int(ch - L'0');
    }
    return std::min(n, maximum);
}

constexpr unsigned char alpha(int transparency) {
    return static_cast<unsigned char>(((100 - std::clamp(transparency, 0, maxTransparency)) * 255 + 50) /
                                      100);
}

// Both layered windows use premultiplied BGRA. Fade the completed background
// once, before compositing artwork, glyphs and controls at their original alpha.
constexpr void fadeBackground(std::uint32_t* pixels, std::size_t count, int transparency) {
    const unsigned opacity = alpha(transparency);
    if (opacity == 255)
        return;
    for (std::size_t i = 0; i < count; ++i) {
        auto p = pixels[i];
        auto channel = [=](unsigned shift) {
            return ((((p >> shift) & 255u) * opacity + 127u) / 255u) << shift;
        };
        pixels[i] = channel(0) | channel(8) | channel(16) | channel(24);
    }
}

constexpr int position(int x, int width, int maximum) {
    return width > 0 ? (std::clamp(x, 0, width) * maximum + width / 2) / width : 0;
}
}
