#pragma once
#include "controls_model.h"

namespace musicbar::prefs {
using namespace controls;
inline Options current;
inline bool editing = false;
inline constexpr ui18::Label labels[] = {ui18::AddToPlaylist,  ui18::Like,       ui18::DislikePermanently,
                                         ui18::SnoozeFor7Days, ui18::PlayPause,  ui18::PreviousTrack,
                                         ui18::NextTrack,      ui18::VolumeDown, ui18::VolumeUp};
static_assert(sizeof(labels) / sizeof(*labels) == actions);

inline void load() {
    DWORD size = sizeof(current);
    Options saved{};
    if (mb::config::portable) {
        if (GetPrivateProfileStructW(L"Controls", L"V2", &saved, sizeof(saved), ini.c_str()) && valid(saved))
            current = saved;
        return;
    }
    if (RegGetValueW(HKEY_CURRENT_USER, launcher::key, L"ControlsV2", RRF_RT_REG_BINARY, nullptr, &saved,
                     &size) == ERROR_SUCCESS &&
        size == sizeof(saved) && valid(saved)) {
        current = saved;
        return;
    }
    LegacyOptions old{};
    size = sizeof(old);
    if (RegGetValueW(HKEY_CURRENT_USER, launcher::key, L"ControlsV1", RRF_RT_REG_BINARY, nullptr, &old,
                     &size) == ERROR_SUCCESS &&
        size == sizeof(old) && valid(migrate(old)))
        current = migrate(old);
    else
        current = defaults(setting(L"Hotkey") != L"0", setting(L"RatingHotkeys") == L"1");
}

inline void clear() {
    for (int i = 0; i < actions; ++i)
        UnregisterHotKey(owner, i + 1);
}

inline int bindKeys(const Options& o) {
    auto snap = media_session::Get();
    const bool library = snap.active && features(snap.appId).buttons() != 0;
    int failed = -1;
    for (int i = 0; i < actions; ++i) {
        WORD k = o.keys[i];
        if (!k || !enabled(i, library))
            continue;
        BYTE flags = HIBYTE(k);
        UINT mods = (i == Quieter || i == Louder) ? 0 : MOD_NOREPEAT;
        if (flags & HOTKEYF_CONTROL)
            mods |= MOD_CONTROL;
        if (flags & HOTKEYF_ALT)
            mods |= MOD_ALT;
        if (flags & HOTKEYF_SHIFT)
            mods |= MOD_SHIFT;
        if (!RegisterHotKey(owner, i + 1, mods, LOBYTE(k)) && failed < 0)
            failed = i;
    }
    return failed;
}

// Source changes can repeatedly rebind shortcuts. Report conflicts only in settings.
inline int conflict = -1;

inline void activate() {
    conflict = bindKeys(current);
}

// Only unregister existing bindings during the transaction.
inline bool commit(HWND h, const Options& next) {
    if (editing)
        return false;
    bool rebind = false;
    for (int i = 0; i < actions; i++)
        rebind |= next.keys[i] != current.keys[i];
    if (!valid(next)) {
        musicbar::dialogs::message(h, ui18::InvalidShortcut(), L"MusicBar", MB_ICONWARNING);
        return false;
    }
    if (rebind)
        clear();
    int failed = rebind ? bindKeys(next) : -1;
    if (failed >= 0) {
        clear();
        auto message = std::wstring(ui18::HotkeyErrorPrefix()) + labels[failed]() + ui18::HotkeyErrorSuffix();
        musicbar::dialogs::message(h, message.c_str(), L"MusicBar", MB_ICONWARNING);
        activate();
        return false;
    }
    auto serialized = next;
    if (mb::config::portable
            ? !WritePrivateProfileStructW(L"Controls", L"V2", &serialized, sizeof(serialized), ini.c_str())
            : RegSetKeyValueW(HKEY_CURRENT_USER, launcher::key, L"ControlsV2", REG_BINARY, &next,
                              sizeof(next)) != ERROR_SUCCESS) {
        if (rebind) {
            clear();
            activate();
        }
        musicbar::dialogs::message(h, ui18::CouldNotSaveSettings(), L"MusicBar", MB_ICONERROR);
        return false;
    }

    if (rebind)
        conflict = -1;
    current = next;
    refresh();
    return true;
}
}

unsigned musicbar::buttonMask() {
    return musicbar::prefs::current.buttons;
}

void musicbar::syncKeys() {
    static int active = -1;
    auto snap = media_session::Get();
    bool next = snap.active && features(snap.appId).buttons() != 0;
    if (active == int(next))
        return;
    prefs::clear();
    active = next;
    if (!prefs::editing)
        prefs::activate();
}
