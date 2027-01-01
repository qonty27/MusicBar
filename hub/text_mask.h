#pragma once
#include <cstdint>

namespace kui {
// White GDI text on black, ANTIALIASED_QUALITY. Average coverage before
// tinting so translucent surfaces never acquire coloured subpixel fringes.
template <int Width, int Height> inline unsigned char coverage(const std::uint32_t* p, int stride) {
    constexpr int count = Width * Height;
    unsigned sum = 0;
    for (int y = 0; y < Height; ++y)
        for (int x = 0; x < Width; ++x)
            sum += (p[y * stride + x] >> 8) & 255;
    return static_cast<unsigned char>((sum + count / 2) / count);
}
}
