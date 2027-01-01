#pragma once
#include "hub/ui_menu.h"
#include "hub/ui_theme.h"

// Adapted from BatteryHub src/main.cpp (see README.md#credits), GPLv3.
namespace musicbar {
void ApplyMenuTheme(bool light) {
    using SetPreferredAppModeFn = int(WINAPI*)(int);
    using FlushMenuThemesFn = void(WINAPI*)();
    static HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static auto setMode = ux ? (SetPreferredAppModeFn)GetProcAddress(ux, MAKEINTRESOURCEA(135)) : nullptr;
    static auto flush = ux ? (FlushMenuThemesFn)GetProcAddress(ux, MAKEINTRESOURCEA(136)) : nullptr;
    if (setMode)
        setMode(light ? 3 : 2);
    if (flush)
        flush();
}

struct MenuIcons {
    kmenu::Menu look;

    void command(UINT id, const char* name) {
        look.decor[id].icon = name;
    }

    void submenu(HMENU m, int pos, const char* name) {
        if (auto sub = GetSubMenu(m, pos))
            look.decor[reinterpret_cast<UINT_PTR>(sub)].icon = name;
    }

    void last(HMENU m, const char* name) {
        submenu(m, GetMenuItemCount(m) - 1, name);
    }

    void toggle(HMENU m, UINT id, const wchar_t* text, bool enabled) {
        auto& d = look.decor[id];
        d.right = enabled ? ui18::On() : ui18::ToggleOff();
        d.text = text;
        auto label = wstring(text) + L" · " + d.right;
        AppendMenuW(m, MF_STRING | (enabled ? MF_CHECKED : 0), id, label.c_str());
    }
};

int showPopup(HMENU menu, MenuIcons& icons) {
    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(owner);
    TPMPARAMS tpm{sizeof(tpm)};
    MONITORINFO mi{sizeof(mi)};
    bool exclude = false;
    if (GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi)) {
        auto& r = tpm.rcExclude;
        r = mi.rcMonitor;
        if (pt.y >= mi.rcWork.bottom)
            r.top = mi.rcWork.bottom;
        else if (pt.y < mi.rcWork.top)
            r.bottom = mi.rcWork.top;
        else if (pt.x < mi.rcWork.left)
            r.right = mi.rcWork.left;
        else if (pt.x >= mi.rcWork.right)
            r.left = mi.rcWork.right;
        exclude = !PtInRect(&mi.rcWork, pt);
    }
    auto& r = tpm.rcExclude;
    bool side = exclude && r.bottom - r.top > r.right - r.left;
    icons.look.menu = menu;
    int id = kmenu::Show(icons.look, owner, pt, exclude ? &r : nullptr, side);
    DestroyMenu(menu);
    PostMessageW(owner, WM_NULL, 0, 0);
    return id;
}
}

namespace musicbar {
inline void loadStudio(kmenu::Menu& look) {
    look.minimal = setting(L"MenuStyle") == L"Minimal";
    kui::theme::minimal = look.minimal;
    auto pulse = setting(L"MenuPulse"), strength = setting(L"MenuGlow");
    look.pulse = pulse == L"0" ? 0 : pulse == L"1" ? 1 : 2;
    look.intensity = appearance::percent(strength, 55);
    kui::theme::glowPercent = look.intensity;
    kui::theme::transparency =
        appearance::percent(setting(L"PlayerTransparency"), 0, appearance::maxTransparency);
}

inline void studioOptions(HMENU root, MenuIcons& icons) {
    auto& look = icons.look;
    loadStudio(look);
    auto sub = CreatePopupMenu();
    auto option = [&](UINT id, const wchar_t* name, bool selected, bool disabled = false) {
        AppendMenuW(sub, MF_STRING | (selected ? MF_CHECKED : 0) | (disabled ? MF_GRAYED : 0), id, name);
    };
    option(40, ui18::StudioCoverColors(), !look.minimal);
    option(41, ui18::MinimalMonochrome(), look.minimal);
    AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
    option(42, ui18::NoAnimation(), look.pulse == 0, look.minimal);
    option(43, ui18::GentlePulse(), look.pulse == 1, look.minimal);
    option(44, ui18::FollowAudioLevel(), look.pulse == 2, look.minimal);
    AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
    option(45, ui18::AdjustAppearance(), false);
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), ui18::MenuAppearance());
    icons.last(root, "look");
}

inline unsigned styleRevision = 0;

inline void saveStudio(int id) {
    const wchar_t* values[] = {L"Studio", L"Minimal", L"0", L"1", L"2"};
    if (!WritePrivateProfileStringW(L"MusicBar", id < 42 ? L"MenuStyle" : L"MenuPulse", values[id - 40],
                                    ini.c_str()))
        dialogs::message(owner, ui18::CouldNotSaveAppearance(), L"MusicBar", MB_OK);
    else {
        kmenu::Menu current;
        loadStudio(current);
        ++styleRevision;
        refresh();
    }
}
}
