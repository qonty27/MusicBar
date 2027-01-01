#pragma once
// MusicBar menus keep a native HMENU fallback for screen readers.
#include <windows.h>

#include <functional>
#include <map>
#include <string>

#include "ui_canvas.h"

namespace kmenu {

struct Decor {
    const char* icon = nullptr; // in the gutter, where the tick would be
    std::wstring text;          // instead of the item's own
    std::wstring right;
};

struct Menu {
    HMENU menu = nullptr;
    std::map<UINT_PTR, Decor> decor; // by command id, or by the submenu's handle
    // Return true after applying a setting in place. Keep menu handles and row order stable.
    std::function<bool(HMENU, UINT)> apply;
    bool compact = false, minimal = false;
    int pulse = 0, intensity = 55;
    bool rtl = false;
};

// Opens the menu at `at` (screen), clear of `exclude` when given (beside it for a `sideways` taskbar), and returns the
// chosen command, 0 for none. `right`: its right edge at `at` instead of its left.
UINT Show(const Menu& m, HWND owner, POINT at, const RECT* exclude, bool sideways, bool right = false);
bool Open();
void Close();

} // namespace kmenu
