#pragma once

namespace musicbar {
inline bool browserPause = true;

inline void setDelay(bool pause, int index) {
    int seconds = browser_audio::delays[index];
    auto key = pause ? L"PauseDelaySeconds" : L"ResumeDelaySeconds";
    if (!WritePrivateProfileStringW(L"MusicBar", key, std::to_wstring(seconds).c_str(), ini.c_str())) {
        musicbar::dialogs::message(owner, ui18::CouldNotSaveDelay(), L"MusicBar", MB_OK);
        return;
    }
    (pause ? browser_audio::pauseSeconds : browser_audio::resumeSeconds).store(seconds);
}

constexpr auto runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

inline bool atLogin() {
    wchar_t command[1024]{};
    DWORD bytes = sizeof(command);
    return RegGetValueW(HKEY_CURRENT_USER, runKey, L"MusicBar", RRF_RT_REG_SZ, nullptr, command, &bytes) ==
               ERROR_SUCCESS &&
           _wcsicmp(command, mb::config::command(mb::config::exe).c_str()) == 0;
}

inline void toggleStartup() {
    LSTATUS error;
    if (atLogin())
        error = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"MusicBar");
    else {
        auto cmd = mb::config::command(mb::config::exe);
        if (cmd.size() > 260) {
            musicbar::dialogs::message(owner, ui18::CouldNotChangeStartupSettings(), L"MusicBar", MB_OK);
            return;
        }
        error = RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"MusicBar", REG_SZ, cmd.c_str(),
                                DWORD((cmd.size() + 1) * sizeof(wchar_t)));
    }
    if (error != ERROR_SUCCESS)
        musicbar::dialogs::message(owner, ui18::CouldNotChangeStartupSettings(), L"MusicBar", MB_OK);
}

inline void toggleBrowser() {
    if (!WritePrivateProfileStringW(L"MusicBar", L"BrowserPause", browserPause ? L"0" : L"1", ini.c_str())) {
        musicbar::dialogs::message(owner, ui18::SettingSaveError(), L"MusicBar", MB_OK);
        return;
    }
    browserPause = !browserPause;
    app_volume::BrowserPause(browserPause);
}
}
