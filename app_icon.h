#include "resource_ids.h"
#pragma once
#include <windows.h>
#include <map>

namespace musicbar {
inline HICON appIcon(int size) {
    // UI-thread cache, with separate handles for each DPI and caption size.
    struct Icons {
        std::map<int, HICON> values;

        ~Icons() {
            for (auto& it : values)
                if (it.second)
                    DestroyIcon(it.second);
        }
    };

    static Icons icons;
    auto& icon = icons.values[size];
    if (!icon)
        icon = static_cast<HICON>(
            LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_MB_APP), IMAGE_ICON, size, size, 0));
    return icon;
}

inline void windowIcons(HWND h) {
    UINT dpi = GetDpiForWindow(h);
    SendMessageW(h, WM_SETICON, ICON_SMALL,
                 reinterpret_cast<LPARAM>(appIcon(GetSystemMetricsForDpi(SM_CXSMICON, dpi))));
    SendMessageW(h, WM_SETICON, ICON_BIG,
                 reinterpret_cast<LPARAM>(appIcon(GetSystemMetricsForDpi(SM_CXICON, dpi))));
}
}
