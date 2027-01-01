#pragma once
#include "core.h"
#include <cmath>
#include <cstdint>

namespace player {
using std::wstring;

// Position samples use 100 ns units. Deadlines use monotonic milliseconds.
struct SeekHold {
    std::uint64_t until = 0;

    void begin(std::uint64_t now) {
        until = now + 1800;
    }

    bool hold(std::uint64_t now, long long target, long long sample, bool valid) {
        if (now >= until || (valid && std::abs(sample - target) <= 5000000LL))
            until = 0;
        return until != 0;
    }
};

struct TrackGap {
    std::uint64_t until = 0;

    bool defer(bool active, bool incoming, std::uint64_t now) {
        if (!active || incoming) {
            until = 0;
            return false;
        }
        if (!until)
            until = now + 650;
        return now < until;
    }
};

struct Hover {
    float level = 0;

    bool step(bool hot, float elapsedMs, bool motion) {
        const float target = hot ? 1.f : 0.f;
        if (!motion)
            level = target;
        else {
            const float delta = elapsedMs / (hot ? 120.f : 180.f);
            level = hot ? std::min(1.f, level + delta) : std::max(0.f, level - delta);
        }
        return level != target;
    }

    float opacity() const {
        return level * level * (3.f - 2.f * level);
    }
};

inline int scroll(int excess, double seconds, double scale) {
    if (excess <= 0 || seconds <= 0)
        return 0;
    double travel = excess / (30 * scale), leg = travel + 0.7;
    double phase = std::abs(std::fmod(seconds, 2 * leg) - leg);
    return int(std::lround(excess * std::clamp((leg - phase - 0.7) / travel, 0., 1.)));
}

inline wstring clockText(long long ticks) {
    auto sec = std::max(0LL, ticks / 10000000);
    return std::to_wstring(sec / 60) + L":" + (sec % 60 < 10 ? L"0" : L"") + std::to_wstring(sec % 60);
}

inline unsigned tint(const std::vector<uint32_t>& art, bool light, unsigned fallback = 0) {
    struct Bin {
        int r = 0, g = 0, b = 0, n = 0, score = 0;
    };

    Bin bins[512]{};
    int best = 0;
    for (size_t i = 0; i < art.size(); i += 4) {
        auto p = art[i];
        if ((p >> 24) < 180)
            continue;
        int r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
        int high = std::max({r, g, b}), sat = high - std::min({r, g, b});
        if (sat < 24 || high < 52)
            continue;
        int k = (r / 32) * 64 + (g / 32) * 8 + b / 32;
        auto& v = bins[k];
        v.r += r;
        v.g += g;
        v.b += b;
        v.n++;
        v.score += sat;
        if (v.score > bins[best].score)
            best = k;
    }
    auto v = bins[best];
    if (!v.n)
        return fallback ? fallback : light ? 0x2266ba : 0x79c6ff;
    int high = std::max({v.r, v.g, v.b});
    auto tone = [&](int c) { return light ? c * 137 / high : 85 + c * 170 / high; };
    return (tone(v.r) << 16) | (tone(v.g) << 8) | tone(v.b);
}
}
