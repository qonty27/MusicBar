#pragma once
#include "ui_canvas.h"
#include "../appearance.h"

namespace kui::theme {
inline constexpr Col background = X(0x161618), sidebar = X(0x1c1c1f);
inline constexpr Col text = X(0xf2f2f4), secondary = X(0xaaaab1);
inline constexpr Col success = X(0x34d399);
inline constexpr Col fallback = X(0xe9ad72), mono = X(0xececef);
inline constexpr wchar_t typeface[] = L"Bahnschrift";
inline constexpr int controlRadius = 8, popupRadius = 12, cardRadius = 20;
inline constexpr int frameMs = 40, toggleMs = 260, coverMs = 950, breathMs = 4600;

// Updated by the controller and media sink on the UI thread only.
inline bool minimal = false;
inline int glowPercent = 55, transparency = 0;
inline Col cover = fallback;

inline Col accent(bool monochrome) {
    return monochrome ? mono : cover;
}

inline Tok palette(bool monochrome, Col tint) {
    Tok t{};
    t.dark = true;
    t.off = X(0x8a8a94);
    t.track = X(0x404045);
    t.warn = X(0xfbbf24);
    t.badF = X(0xf87171);
    t.win = background;
    t.card = monochrome ? X(0x151517) : X(0x19191b);
    t.panel = sidebar;
    t.field = t.well = X(0x131315);
    t.btn = X(0x2d2d31);
    t.fg = text;
    t.sub = secondary;
    t.line = XA(0xffffff, .09f);
    t.acc = Mix(monochrome ? mono : tint, X(0xffffff), .32f);
    t.pri = t.acc;
    t.priFg = X(0x101012);
    t.sel = Mix(t.panel, t.acc, .12f);
    return t;
}

inline Tok palette() {
    return palette(minimal, cover);
}
}
