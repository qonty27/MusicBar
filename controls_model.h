#pragma once
#include <cstdint>

namespace controls {
// Keep the first four registry slots and WM_HOTKEY IDs stable.
enum Action { Playlist, Like, Dislike, Snooze, PlayPause, Previous, Next, Quieter, Louder, actions };

constexpr int basicCount = actions - PlayPause;

constexpr int actionAt(int row) {
    return (row + PlayPause) % actions;
}

constexpr bool enabled(int action, bool library) {
    return action >= 0 && action < actions && (action >= PlayPause || library);
}

struct LegacyOptions {
    std::uint32_t buttons;
    std::uint16_t keys[4];
};

constexpr unsigned allButtons = 127;

struct Options {
    std::uint32_t buttons = allButtons;
    std::uint16_t keys[actions] = {0x0631, 0, 0, 0}; // HOTKEYF_CONTROL | HOTKEYF_ALT, 1
};

inline Options migrate(const LegacyOptions& saved) {
    Options o;
    o.buttons = saved.buttons;
    for (int i = 0; i < 4; i++)
        o.keys[i] = saved.keys[i];
    return o;
}

inline Options defaults(bool add, bool ratings) {
    Options o;
    if (!add)
        o.keys[0] = 0;
    if (ratings) {
        o.keys[1] = 0x064c;
        o.keys[2] = 0x0644;
    }
    return o;
}

inline bool validKey(unsigned k) {
    if (!k)
        return true;
    unsigned vk = k & 255, flags = k >> 8;
    return flags < 16 && (flags & 6) && vk && vk != 0x7b && vk != 0x5b && vk != 0x5c && vk != 0x10 &&
           vk != 0x11 && vk != 0x12;
}

inline bool valid(const Options& o) {
    if (o.buttons > allButtons)
        return false;
    for (int i = 0; i < actions; ++i) {
        if (!validKey(o.keys[i]))
            return false;
        for (int j = 0; j < i; ++j)
            if (o.keys[i] && ((o.keys[i] & 0x7ff) == (o.keys[j] & 0x7ff)))
                return false;
    }
    return true;
}

inline bool visible(unsigned mask, int index, bool idle, int compact) {
    if (index < 0 || index >= 7)
        return false;
    if (idle)
        return index == 1;
    if (compact == 2 && index >= 3 && index <= 5)
        return false;
    return (mask & (1u << index)) != 0;
}
}
