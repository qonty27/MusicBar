#include "resource_ids.h"
#include "hub/i18n.h"
#include "browser_audio.h"
#include "player_model.h"
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <thread>
#include <memory>
#include <atomic>
#include "config_path.h"
#include "workers.h"
#include "services/yandex/api.h"
#include "app_icon.h"
#include "hub/bridge.h"
#include "hub/now_playing.h"
#include "hub/widget.h"
#include "hub/media_session.h"
#include "hub/app_volume.h"
#include "hub/volume_popup.h"

namespace musicbar {
using std::wstring;
HWND owner{};
constexpr UINT trayEvent = WM_MB_TRAY, openMenu = WM_MB_MENU, done = WM_MB_DONE, openCenter = WM_MB_CENTER;
UINT explorer = RegisterWindowMessageW(L"TaskbarCreated");
wstring appId, audioKey, ini, kind;
std::atomic_bool busy = false;

wstring setting(const wchar_t* key) {
    wchar_t value[1024]{};
    GetPrivateProfileStringW(L"MusicBar", key, L"", value, 1024, ini.c_str());
    return value;
}

void applyLanguage() {
    ui18::select(setting(L"Language"), PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_RUSSIAN);
}

bool light() {
    DWORD v = 0, size = sizeof(v);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &size);
    return v != 0;
}

void tray(DWORD op) {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof(n);
    n.hWnd = owner;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    n.uCallbackMessage = trayEvent;
    n.hIcon = appIcon(GetSystemMetrics(SM_CXSMICON));
    wcscpy_s(n.szTip, ui18::MusicbarRightClickForMenu());
    Shell_NotifyIconW(op, &n);
}
}

#include "dialog_style.h"
#include "startup.h"
#include "music_launch.h"
#include "ynison/native.h"
#include "account.h"
#include "ynison/bridge.h"
#include "ynison/desktop.h"
#include "idle_player.h"
#include "controls.h"
#include "menu.h"
#include "timed_menu.h"

namespace musicbar {
void wave(int mode) {
    if (mode >= 1 && mode <= 3 && features(media_session::Get().appId).waves)
        remote::start(static_cast<ynison::Mode>(mode));
}

void settings() {
    PostMessageW(owner, openCenter, 0, 0);
}

void exitApp() {
    PostMessageW(owner, WM_CLOSE, 0, 0);
}

void menuRequest(bool dislike) {
    PostMessageW(owner, openMenu, dislike, 0);
}

void selectAudio(wstring key) {
    if (mb::config::portable) {
        if (!WritePrivateProfileStringW(L"MusicBar", L"AudioKey", key.c_str(), ini.c_str())) {
            notify(ui18::CouldNotSaveSettings());
            return;
        }
    } else
        RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\MusicBar", L"AudioKey", REG_SZ, key.c_str(),
                        DWORD((key.size() + 1) * sizeof(wchar_t)));
    audioKey = key;
    refresh();
}
}

#include "studio_center.h"
#include "ynison/recovery.h"

namespace musicbar {
void playbackResumed() {
    if (!recovery::allowed())
        return;
    auto now = GetTickCount64();
    if (recovery::wake.waitingForPlayback) {
        auto h = ynison::startup::helperProcess.h;
        if (!h || WaitForSingleObject(h, 0) != WAIT_TIMEOUT)
            return;
        recovery::wake.playback(now);
        ynison::native::wakeUntil = recovery::wake.until;
    }
    if (recovery::wake.active(now))
        recovery::start();
}

void pickPlaybackPlaylist() {
    if (busy) {
        notify(ui18::RequestAlreadyInProgress());
        return;
    }
    if (!remote::enabled || user.empty()) {
        notify(ui18::RemoteUnavailable());
        return;
    }
    if (playlists.empty()) {
        notify(ui18::ChooseAPlaylist());
        return;
    }
    const auto uid = user;
    std::vector<wstring> ids;
    auto list = CreatePopupMenu();
    if (!list)
        return;
    for (const auto& item : playlists) {
        if (ids.size() >= 50000)
            break;
        if (AppendMenuW(list, MF_STRING, ids.size() + 1, mb::menuText(item.title).c_str()))
            ids.push_back(item.kind);
    }
    MenuIcons icons;
    loadStudio(icons.look);
    icons.look.compact = true;
    int n = showPopup(list, icons);
    if (n > 0 && size_t(n) <= ids.size() && user == uid)
        remote::start(ynison::Mode::Playlist, ids[n - 1]);
}

void offerPlayerSync() {
    if (!ynison::startup::needsSyncOffer(ynison::native::enabled, !savedUid.empty(),
                                         setting(L"YnisonDesktop532")))
        return;
    toggleLinked(center::window ? center::window : owner, true);
}

void menu() {
    bool theme = light();
    ApplyMenuTheme(theme);
    MenuIcons icons;
    TimersMenu timers;
    auto root = CreatePopupMenu();
    if (!user.empty()) {
        playlistMenu(root);
        icons.last(root, "playlist");
        icons.command(11, "refresh");
        timers.append(root, icons);
    }
    icons.toggle(root, 21, ui18::AutoPause(), browserPause);
    icons.command(21, "volume");
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING, 48, ui18::Settings());
    icons.command(48, "settings");
    studioOptions(root, icons);
    if (canOpenPlayer())
        AppendMenuW(root, MF_STRING, 23, ui18::OpenPlayer());
    AppendMenuW(root, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(root, MF_STRING, 3, ui18::Exit());
    icons.command(3, "power");
    // The native screen-reader fallback still returns a command after closing.
    auto apply = [&](HMENU current, UINT id) -> bool {
        auto check = [&](UINT item, bool on) {
            CheckMenuItem(current, item, MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
        };
        auto toggle = [&](bool on) {
            check(id, on);
            icons.look.decor[id].right = on ? ui18::On() : ui18::ToggleOff();
        };
        if (id >= 40 && id <= 44) {
            saveStudio(id);
            auto& style = icons.look;
            loadStudio(style);
            check(40, !style.minimal);
            check(41, style.minimal);
            for (int i = 0; i < 3; i++) {
                check(42 + i, style.pulse == i);
            }
            for (UINT i = 42; i <= 44; i++)
                EnableMenuItem(current, i, MF_BYCOMMAND | (style.minimal ? MF_GRAYED : MF_ENABLED));
        } else if (id == 21) {
            toggleBrowser();
            toggle(browserPause);
        } else if (id >= IDM_MB_PLAYLIST && id - IDM_MB_PLAYLIST < playlists.size()) {
            accountChoice(int(id));
            for (UINT i = 0; i < playlists.size() && i < 50000; i++)
                check(IDM_MB_PLAYLIST + i, kind == playlists[i].kind);
        } else
            return false;
        return true;
    };
    icons.look.apply = apply;
    int choice = showPopup(root, icons);
    if (choice >= 40 && choice <= 44) {
        saveStudio(choice);
        return;
    }
    if (choice == 45) {
        center::open(1);
        return;
    }
    if (choice >= IDM_MB_TIMER && choice < IDM_MB_PLAYLIST) {
        timers.select(choice);
        return;
    }
    if (choice == 11 || choice >= IDM_MB_PLAYLIST)
        accountChoice(choice);
    else if (choice == 48)
        center::open();
    else if (choice == 21)
        toggleBrowser();
    else if (choice == 23)
        openPlayer();
    else if (choice == 3)
        DestroyWindow(owner);
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == explorer && owner) {
        tray(NIM_ADD);
        return 0;
    }
    switch (m) {
    case ynison::startup::startupResult:
        if (sessionResult(w, l))
            recovery::linked();
        return 0;
    case recovery::changed:
        if (!recovery::suspended)
            recovery::start();
        return 0;
    case recovery::completed:
        recovery::finish();
        return 0;
    case WM_POWERBROADCAST:
        if (w == PBT_APMSUSPEND || w == PBT_APMRESUMEAUTOMATIC ||
            (w == PBT_APMRESUMESUSPEND && recovery::suspended)) {
            ++ynison::native::powerEpoch;
            ynison::startup::powerBoundary();
            cold::finish();
            clearUpcoming();
            recovery::suspended = w == PBT_APMSUSPEND;
            recovery::cancel();
            if (!recovery::suspended) {
                recovery::wake.begin(GetTickCount64());
            } else
                recovery::wake = {};
            ynison::native::wakeUntil = recovery::wake.until;
            if (ynison::native::enabled) {
                KillTimer(owner, 42);
                ++generation;
                if (!recovery::suspended) {
                    waveMode = 0;
                    if (recovery::allowed())
                        recovery::start();
                    else
                        scheduleCheck(false);
                }
            }
        }
        return TRUE;
    case WM_TIMER:
        if (w == recovery::timer)
            recovery::tick();
        else if (w == launcher::sessionTimer)
            watchSession();
        else if (w == launcher::trayTimer)
            watchStartup();
        else if (w == 42)
            checkLater();
        else if (w == 43)
            expireTimers();
        else if (w == cold::timer)
            cold::tick();
        return 0;
    case WM_SETTINGCHANGE: {
        const bool old = ui18::english();
        applyLanguage();
        if (old != ui18::english() && !mb::stopping) {
            lastStatus.clear();
            tray(NIM_MODIFY);
            if (center::window) {
                SetWindowTextW(center::window, ui18::SettingsTitle());
                if (!center::processing)
                    center::populate(center::window);
            }
        }
        now_playing::RefreshMotion();
        return 0;
    }
    case trayEvent:
        if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU)
            menuRequest();
        if (l == WM_LBUTTONUP)
            refresh();
        return 0;
    case openCenter:
        center::open();
        return 0;
    case openMenu:
        if (kmenu::Open())
            kmenu::Close();
        else if (w)
            dislikeMenu();
        else
            menu();
        return 0;
    case WM_HOTKEY: {
        if (prefs::editing || w < 1 || w > controls::actions)
            return 0;
        auto snap = media_session::Get();
        int action = int(w) - 1;
        if (!controls::enabled(action, snap.active && features(snap.appId).buttons() != 0))
            return 0;
        using Cmd = media_session::Command;
        switch (action) {
        case controls::Playlist:
            addTrack();
            break;
        case controls::Like:
        case controls::Dislike:
            rateTrack(action == controls::Dislike);
            break;
        case controls::Snooze:
            snooze();
            break;
        case controls::PlayPause:
            if (!snap.active || (!snap.playing && canResumeLinked(snap.appId)))
                playIdle();
            else if (snap.canPlayPause)
                media_session::Send(Cmd::PlayPause);
            break;
        case controls::Previous:
            if (snap.active && snap.canPrevious)
                media_session::Send(Cmd::Previous);
            break;
        case controls::Next:
            if (snap.active && snap.canNext)
                media_session::Send(Cmd::Next);
            break;
        case controls::Quieter:
        case controls::Louder:
            if (!now_playing::VolumeStep(action == controls::Louder))
                notify(ui18::PlayerVolumeUnavailable());
            break;
        }
        return 0;
    }
    case done: {
        auto msg = replies.take();
        if (msg && !mb::stopping) {
            const bool retry =
                (msg->remote &&
                 (recovery::transient(msg->message) ||
                  (msg->message == ui18::DesktopOffline() && recovery::wake.active(GetTickCount64())))) ||
                (msg->upcoming && recovery::transient(msg->upcoming->status)) ||
                (msg->silentLoad && !msg->connected && user.empty() && recovery::transient(msg->message));
            if (msg->silentLoad && !msg->connected && !retry && recovery::restoring)
                recovery::cancel();
            receive(*msg);
            if (retry && !recovery::plan.expires)
                recovery::start();
        }
        return 0;
    }
    case WM_DESTROY:
        mb::stopping = true;
        replies.close();
        recovery::shutdown();
        if (kmenu::Open())
            kmenu::Close();
        if (center::window)
            DestroyWindow(center::window);
        cold::finish();
        releaseSessionMonitor();

        {
            prefs::clear();
            stopStartupWatch();
            tray(NIM_DELETE);
            volume_popup::Close();
            now_playing::Disable();
            app_volume::Shutdown();
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR args, int) {
    using namespace musicbar;
    if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32))
        return 1;
    // Private events have distinct purposes. A wake event never requests Play.
    HANDLE wakeEvent = nullptr, playEvent = nullptr, cycleEvent = nullptr, controllerProcess = nullptr;
    if (!_wcsnicmp(args, L"--music-session", 15)) {
        if (auto suffix = wcsstr(args, L" --wake=")) {
            auto inherited = [](wchar_t* arg, wchar_t** end) -> HANDLE {
                if (*arg < L'1' || *arg > L'9')
                    return nullptr;
                auto value = wcstoull(arg, end, 10);
                if (value >= static_cast<ULONG_PTR>(-1))
                    return nullptr;
                auto h = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(value));
                DWORD flags = 0;
                return h && GetHandleInformation(h, &flags) && (flags & HANDLE_FLAG_INHERIT) ? h : nullptr;
            };
            wchar_t* end = nullptr;
            wakeEvent = inherited(suffix + 8, &end);
            if (*end == L',')
                playEvent = inherited(end + 1, &end);
            if (*end == L',')
                cycleEvent = inherited(end + 1, &end);
            if (*end == L',')
                controllerProcess = inherited(end + 1, &end);
            if (!controllerProcess || *end || !wakeEvent || !playEvent || !cycleEvent ||
                wakeEvent == playEvent || wakeEvent == cycleEvent || playEvent == cycleEvent)
                return 2;
            *suffix = 0;
        }
    }
    const bool sessionPlay = _wcsicmp(args, L"--music-session-play") == 0;
    const bool sessionTray = sessionPlay || _wcsicmp(args, L"--music-session-tray") == 0;
    if (sessionTray || _wcsicmp(args, L"--music-session") == 0) {
        if (!controllerProcess || !mb::config::init())
            return 2;
        ini = mb::config::file;
        applyLanguage();
        Apartment apt;
        return ynison::startup::keeper(sessionTray, sessionPlay, wakeEvent, playEvent, cycleEvent,
                                       controllerProcess);
    }
    auto mutex = CreateMutexW(nullptr, FALSE, L"Local\\MusicBar.Single");
    if (!mutex || GetLastError() == ERROR_ALREADY_EXISTS)
        return 0;
    if (*args && _wcsicmp(args, L"--ynison-native") != 0)
        return 2;
    remote::enabled = ynison::native::enabled = true;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    INITCOMMONCONTROLSEX cc{sizeof(cc), ICC_WIN95_CLASSES | ICC_HOTKEY_CLASS};
    InitCommonControlsEx(&cc);
    if (!mb::config::init()) {
        MessageBoxW(nullptr, L"Cannot open MusicBar.ini in the application folder or LocalAppData.",
                    L"MusicBar", MB_ICONERROR);
        return 1;
    }
    ini = mb::config::file;
    applyLanguage();
    {
        kmenu::Menu initial;
        loadStudio(initial);
    }
    appId = setting(L"AppId");
    if (!appId.empty() && !services::playerSource(appId, setting(L"PlayerLabel"))) {
        appId.clear();
        WritePrivateProfileStringW(L"MusicBar", L"AppId", nullptr, ini.c_str());
        WritePrivateProfileStringW(L"MusicBar", L"PlayerLabel", nullptr, ini.c_str());
    }
    media_session::SelectSource(appId);
    WNDCLASSW cls{};
    cls.hInstance = inst;
    cls.lpfnWndProc = proc;
    cls.lpszClassName = L"MusicBarController";
    cls.hIcon = appIcon(GetSystemMetrics(SM_CXICON));
    cls.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&cls);
    owner = CreateWindowExW(WS_EX_TOOLWINDOW, cls.lpszClassName, L"MusicBar", WS_POPUP, 60, 60, 480, 65,
                            nullptr, nullptr, inst, nullptr);
    if (!owner)
        return 1;
    {
        wchar_t key[4096]{};
        DWORD len = sizeof(key);
        if (mb::config::portable)
            audioKey = setting(L"AudioKey");
        else if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\MusicBar", L"AudioKey", RRF_RT_REG_SZ, nullptr,
                              key, &len) == ERROR_SUCCESS)
            audioKey = key;
        prefs::load();
        tray(NIM_ADD);
        now_playing::Enable(inst);
        browser_audio::pauseSeconds = browser_audio::delaySetting(setting(L"PauseDelaySeconds"));
        browser_audio::resumeSeconds = browser_audio::delaySetting(setting(L"ResumeDelaySeconds"));
        browserPause = setting(L"BrowserPause") != L"0";
        if (browserPause)
            app_volume::BrowserPause(true);
        SetTimer(owner, 43, 60000, nullptr);
        recovery::listen();
        restore();
        // Windows credentials are shared, but each installation keeps its own consent.
        // Ask before choosing the launch route, without waiting for playlist refresh.
        offerPlayerSync();
        if (!mb::stopping)
            startMusic();
        syncKeys();
    }
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!center::window || !IsDialogMessageW(center::window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        // An exhausted message queue already has work to wake this loop.
        if (!mb::stopping) {
            const unsigned missed = replies.takeDeferred();
            for (unsigned i = 0; i < missed && !mb::stopping; ++i)
                SendMessageW(owner, done, 0, 0);
        }
    }
    mb::stopping = true;
    widget::StopLookup();
    for (auto& job : workers)
        job.wait();
    workers.clear();
    winrt::uninit_apartment();
    CloseHandle(mutex);
    return 0;
}
