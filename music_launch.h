#pragma once
#include "player_trust.h"
#include <tlhelp32.h>
#include <shlobj.h>

namespace musicbar {
inline bool launchMusic = false, trayLaunch = false;

namespace launcher {
inline constexpr UINT_PTR trayTimer = 44, sessionTimer = 48;
inline HANDLE sessionProcess = nullptr;
inline ULONGLONG sessionUntil = 0;
inline HANDLE startupProcess = nullptr;
inline ULONGLONG startupUntil = 0, hiddenSince = 0;
constexpr auto key = L"Software\\MusicBar";
inline constexpr const wchar_t* names[] = {L"Яндекс Музыка.exe", L"Yandex Music.exe", L"YandexMusic.exe"};

inline bool playerName(const wchar_t* name) {
    for (auto candidate : names)
        if (!_wcsicmp(candidate, name))
            return true;
    return false;
}

inline bool valid(const wstring& path) {
    if (!mb::diskPath(path) || path.size() < 4 || path[1] != L':' || path[2] != L'\\' ||
        !playerName(path.c_str() + path.rfind(L'\\') + 1))
        return false;
    auto attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

inline wstring findPlayer() {
    wchar_t saved[4096]{};
    DWORD bytes = sizeof(saved);
    if (RegGetValueW(HKEY_CURRENT_USER, key, L"MusicPath", RRF_RT_REG_SZ, nullptr, saved, &bytes) ==
            ERROR_SUCCESS &&
        valid(saved) && trustedPlayer(saved))
        return saved;
    for (auto folder : {CSIDL_LOCAL_APPDATA, CSIDL_PROGRAM_FILES, CSIDL_PROGRAM_FILESX86}) {
        wchar_t dir[MAX_PATH]{};
        if (FAILED(SHGetFolderPathW(nullptr, folder, nullptr, SHGFP_TYPE_CURRENT, dir)))
            continue;
        for (auto name : names) {
            auto path = wstring(dir) +
                        (folder == CSIDL_LOCAL_APPDATA ? L"\\Programs\\YandexMusic\\" : L"\\YandexMusic\\") +
                        name;
            if (valid(path) && trustedPlayer(path))
                return path;
        }
    }
    return {};
}

inline bool running() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return true;
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    PROCESSENTRY32W e{};
    e.dwSize = sizeof(e);
    bool found = false;
    if (Process32FirstW(snap, &e))
        do {
            DWORD sid = 0;
            if (!playerName(e.szExeFile) || !ProcessIdToSessionId(e.th32ProcessID, &sid) || sid != session)
                continue;
            found = true;
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID);
            if (!process)
                continue;
            wchar_t file[4096]{};
            DWORD n = 4096;
            bool ok = QueryFullProcessImageNameW(process, 0, file, &n) && valid(file);
            CloseHandle(process);
            if (ok && trustedPlayer(file)) {
                RegSetKeyValueW(HKEY_CURRENT_USER, key, L"MusicPath", REG_SZ, file,
                                (n + 1) * sizeof(wchar_t));
                break;
            }
        } while (Process32NextW(snap, &e));
    CloseHandle(snap);
    return found;
}

inline bool mainWindow(HWND h, bool inspectMinimized = false) {
    if (GetWindow(h, GW_OWNER) || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
        return false;
    wchar_t cls[64]{};
    GetClassNameW(h, cls, 64);
    if (wcscmp(cls, L"Chrome_WidgetWin_1"))
        return false;
    RECT r{};
    if (inspectMinimized && IsIconic(h)) {
        WINDOWPLACEMENT wp{};
        wp.length = sizeof(wp);
        if (!GetWindowPlacement(h, &wp))
            return false;
        r = wp.rcNormalPosition;
    } else if (!GetWindowRect(h, &r))
        return false;
    if (r.right - r.left < 300 || r.bottom - r.top < 180)
        return false;
    DWORD id = 0, sid = 0, current = 0;
    GetWindowThreadProcessId(h, &id);
    if (!id || !ProcessIdToSessionId(id, &sid) || !ProcessIdToSessionId(GetCurrentProcessId(), &current) ||
        sid != current)
        return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id);
    if (!p)
        return false;
    wchar_t path[4096]{};
    DWORD n = 4096;
    bool ok = QueryFullProcessImageNameW(p, 0, path, &n) && valid(path);
    CloseHandle(p);
    return ok;
}

inline BOOL CALLBACK findWindow(HWND h, LPARAM data) {
    if (!mainWindow(h, true))
        return TRUE;
    auto& best = *reinterpret_cast<HWND*>(data);
    auto priority = [](HWND w) { return !w ? 0 : !IsWindowVisible(w) ? 1 : IsIconic(w) ? 2 : 3; };
    if (priority(h) > priority(best))
        best = h;
    return priority(best) < 3;
}

inline HWND playerWindow() {
    HWND h = nullptr;
    EnumWindows(findWindow, reinterpret_cast<LPARAM>(&h));
    return h;
}
}

inline bool hiddenPlayer() {
    auto h = launcher::playerWindow();
    return h && (!IsWindowVisible(h) || IsIconic(h));
}

inline void stopStartupWatch() {
    KillTimer(owner, launcher::trayTimer);
    if (launcher::startupProcess)
        CloseHandle(launcher::startupProcess);
    launcher::startupProcess = nullptr;
    launcher::hiddenSince = 0;
}

inline void watchStartup() {
    auto process = launcher::startupProcess;
    if (!process || WaitForSingleObject(process, 0) != WAIT_TIMEOUT ||
        GetTickCount64() >= launcher::startupUntil) {
        stopStartupWatch();
        return;
    }
    HWND h = launcher::playerWindow();
    DWORD pid = 0;
    if (!h || !GetWindowThreadProcessId(h, &pid) || pid != GetProcessId(process))
        return;
    if (!IsWindowVisible(h)) {
        auto now = GetTickCount64();
        if (!launcher::hiddenSince)
            launcher::hiddenSince = now;
        if (now - launcher::hiddenSince >= 2000)
            stopStartupWatch();
        return;
    }
    // Only hide the first window of the process that we started.
    stopStartupWatch();
    if (!ShowWindowAsync(h, SW_HIDE))
        notify(ui18::PlayerWindowStayedOpen());
}

inline void toggleTrayLaunch() {
    if (!WritePrivateProfileStringW(L"MusicBar", L"TrayLaunch", trayLaunch ? L"0" : L"1", ini.c_str())) {
        notify(ui18::CouldNotSaveSetting());
        return;
    }
    trayLaunch = !trayLaunch;
    if (!trayLaunch)
        stopStartupWatch();
}

inline void toggleMusicLaunch() {
    if (!launchMusic && !launcher::running() && launcher::findPlayer().empty()) {
        musicbar::dialogs::message(owner, ui18::OpenThePlayerAndEnableThis(), L"MusicBar", MB_OK);
        return;
    }
    if (!WritePrivateProfileStringW(L"MusicBar", L"StartMusicInTray", launchMusic ? L"0" : L"1",
                                    ini.c_str())) {
        musicbar::dialogs::message(owner, ui18::SettingSaveError(), L"MusicBar", MB_OK);
        return;
    }
    launchMusic = !launchMusic;
    if (!launchMusic)
        stopStartupWatch();
}

inline bool openVerifiedPlayer(const wstring& path) {
    launcher::PlayerLock verified(path);
    if (!verified) {
        notify(ui18::CouldNotVerifyThePlayerOpen());
        return false;
    }
    auto dir = path.substr(0, path.rfind(L'\\'));
    if (INT_PTR(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL)) <= 32) {
        notify(ui18::CouldNotOpenPlayer());
        return false;
    }
    return true;
}

inline void showPlayer() {
    stopStartupWatch();
    // Let the running client handle activation just like a shortcut launch.
    // Never force a hidden Chromium window visible behind Electron's back.
    auto h = launcher::playerWindow();
    DWORD pid = 0;
    if (h && GetWindowThreadProcessId(h, &pid) && pid) {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (process) {
            wchar_t file[4096]{};
            DWORD n = 4096;
            bool ok = QueryFullProcessImageNameW(process, 0, file, &n) != FALSE;
            CloseHandle(process);
            if (ok && launcher::valid(file) && launcher::trustedPlayer(file)) {
                openVerifiedPlayer(file);
                return;
            }
        }
    }
    notify(ui18::CouldNotVerifyThePlayerOpen());
}

inline bool launchNormally(bool toTray = false) {
    auto path = launcher::findPlayer();
    if (path.empty()) {
        notify(ui18::NoVerifiedPlayerFoundOpenIt());
        return false;
    }
    auto dir = path.substr(0, path.rfind(L'\\'));
    if (toTray) {
        launcher::PlayerLock verified(path);
        if (!verified) {
            notify(ui18::CouldNotVerifyThePlayerOpen());
            return false;
        }
        SHELLEXECUTEINFOW start{};
        start.cbSize = sizeof(start);
        start.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        start.lpVerb = L"open";
        start.lpFile = path.c_str();
        start.lpDirectory = dir.c_str();
        start.nShow = SW_HIDE;
        if (!ShellExecuteExW(&start)) {
            notify(ui18::CouldNotStartPlayer());
            return false;
        }
        if (start.hProcess) {
            stopStartupWatch();
            launcher::startupProcess = start.hProcess;
            launcher::startupUntil = GetTickCount64() + 12000;
            if (!SetTimer(owner, launcher::trayTimer, 100, nullptr))
                stopStartupWatch();
        }
        return true;
    }
    return openVerifiedPlayer(path);
}

// App ids are resolved only within Windows AppsFolder. Never execute an INI
// value as a path, command line or URI.
inline bool yandexTarget() {
    if (!appId.empty())
        return services::identify(appId) == services::Provider::Yandex;
    auto current = media_session::Get().appId;
    if (!current.empty())
        return services::identify(current) == services::Provider::Yandex;
    return !launcher::findPlayer().empty() || launcher::playerWindow() != nullptr;
}

inline bool registeredPlayer(const wstring& id, bool launch = false) {
    if (id.empty() || id.size() > 512 || id.find_first_of(L"/\\:\"") != wstring::npos ||
        id.find(L"..") != wstring::npos)
        return false;
    winrt::com_ptr<IShellItem> item;
    if (FAILED(SHCreateItemInKnownFolder(FOLDERID_AppsFolder, 0, id.c_str(), __uuidof(IShellItem),
                                         item.put_void())))
        return false;
    if (!launch)
        return true;
    PIDLIST_ABSOLUTE pidl = nullptr;
    if (FAILED(SHGetIDListFromObject(item.get(), &pidl)))
        return false;
    SHELLEXECUTEINFOW info{sizeof(info)};
    info.fMask = SEE_MASK_IDLIST | SEE_MASK_NOASYNC;
    info.lpIDList = pidl;
    info.nShow = SW_SHOWNORMAL;
    bool ok = ShellExecuteExW(&info) != FALSE;
    CoTaskMemFree(pidl);
    return ok;
}

inline bool canOpenPlayer() {
    if (yandexTarget())
        return hiddenPlayer();
    return registeredPlayer(appId.empty() ? media_session::Get().appId : appId);
}

inline void openPlayer() {
    if (yandexTarget()) {
        showPlayer();
        return;
    }
    if (!registeredPlayer(appId.empty() ? media_session::Get().appId : appId, true))
        notify(ui18::OpenPlayerManually());
}

inline wstring launchKey() {
    return appId.empty() || yandexTarget() ? L"StartMusicInTray" : L"LaunchSelected";
}

inline void readLaunch() {
    launchMusic = launchKey() == L"StartMusicInTray" ? setting(L"StartMusicInTray") == L"1"
                                                     : setting(L"LaunchSelected") == appId;
    trayLaunch = setting(L"TrayLaunch") == L"1";
}

inline bool canLaunch() {
    if (!appId.empty())
        return yandexTarget() || registeredPlayer(appId);
    return yandexTarget();
}

inline void toggleSelectedLaunch() {
    if (launchKey() == L"StartMusicInTray") {
        toggleMusicLaunch();
        return;
    }
    if (WritePrivateProfileStringW(L"MusicBar", L"LaunchSelected", launchMusic ? L"" : appId.c_str(),
                                   ini.c_str()))
        readLaunch();
    else
        notify(ui18::CouldNotSaveSetting());
}

inline bool linkedLaunch(bool tray);

inline void startMusic() {
    readLaunch();
    if (!launchMusic || !canLaunch())
        return;
    if (launchKey() != L"StartMusicInTray") {
        auto list = media_session::Sources();
        if (std::none_of(list.begin(), list.end(), [](auto& source) { return source.id == appId; }))
            registeredPlayer(appId, true);
        return;
    }
    linkedLaunch(trayLaunch);
}
}
