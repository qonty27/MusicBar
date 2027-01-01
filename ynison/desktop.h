#include "../resource_ids.h"
#pragma once
#include <stdexcept>
#include <array>
#include "desktop_profile.h"
#include "recovery_policy.h"

namespace ynison::startup {
inline constexpr UINT startupResult = WM_MB_STARTUP;

struct File {
    HANDLE h = nullptr;
    File() = default;
    File(const File&) = delete;
    File& operator=(const File&) = delete;

    void close() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
        h = nullptr;
    }

    ~File() {
        close();
    }
};

struct Attributes {
    std::vector<BYTE> data;
    LPPROC_THREAD_ATTRIBUTE_LIST list = nullptr;

    template <size_t N> bool init(HANDLE (&handles)[N]) {
        SIZE_T n = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &n);
        data.resize(n);
        auto p = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(data.data());
        if (!InitializeProcThreadAttributeList(p, 1, 0, &n))
            return false;
        list = p;
        return UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles),
                                         nullptr, nullptr) != FALSE;
    }

    ~Attributes() {
        if (list)
            DeleteProcThreadAttributeList(list);
    }
};

struct Controller {
    HANDLE process;
    HWND window = nullptr;

    bool alive() const {
        DWORD pid = 0;
        return WaitForSingleObject(process, 0) == WAIT_TIMEOUT && window &&
               GetWindowThreadProcessId(window, &pid) && pid == GetProcessId(process);
    }

    static BOOL CALLBACK locate(HWND h, LPARAM data) {
        auto& self = *reinterpret_cast<Controller*>(data);
        DWORD pid = 0;
        wchar_t name[64]{};
        if (GetWindowThreadProcessId(h, &pid) && pid == GetProcessId(self.process) &&
            GetClassNameW(h, name, 64) && !wcscmp(name, L"MusicBarController")) {
            self.window = h;
            return FALSE;
        }
        return TRUE;
    }

    bool verify() {
        wchar_t own[32768]{}, other[32768]{};
        DWORD size = 32768, n = GetModuleFileNameW(nullptr, own, 32768);
        if (!n || n >= 32768 || !QueryFullProcessImageNameW(process, 0, other, &size) || n != size ||
            wcscmp(own, other))
            return false;
        EnumWindows(locate, reinterpret_cast<LPARAM>(this));
        return alive();
    }
};

struct Desktop {
    File tx, rx, process;

    bool launch(const wstring& exe, bool tray) {
        musicbar::launcher::PlayerLock verified(exe);
        if (!verified)
            return false;
        File read, write;
        if (!CreatePipe(&read.h, &tx.h, nullptr, 65536) || !CreatePipe(&rx.h, &write.h, nullptr, 65536))
            return false;
        HANDLE handles[] = {read.h, write.h};
        for (auto h : handles)
            if (!SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT))
                return false;
        Attributes attrs;
        if (!attrs.init(handles))
            return false;
        // UCRT inherited descriptor table, matching the laboratory stdio layout.
        constexpr int count = 5;
        std::array<BYTE, sizeof(int) + count + count * sizeof(HANDLE)> descriptors{};
        memcpy(descriptors.data(), &count, sizeof(count));
        for (int i = 0; i < count; ++i) {
            HANDLE h = i < 3 ? INVALID_HANDLE_VALUE : handles[i - 3];
            descriptors[sizeof(int) + i] = i < 3 ? 0 : 0x09;
            memcpy(descriptors.data() + sizeof(int) + count + i * sizeof(HANDLE), &h, sizeof(h));
        }
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.lpAttributeList = attrs.list;
        si.StartupInfo.cbReserved2 = WORD(descriptors.size());
        si.StartupInfo.lpReserved2 = descriptors.data();
        if (tray) {
            si.StartupInfo.dwFlags |= STARTF_USESHOWWINDOW;
            si.StartupInfo.wShowWindow = SW_HIDE;
        }
        PROCESS_INFORMATION pi{};
        auto dir = exe.substr(0, exe.rfind(L'\\'));
        auto cmd = L"\"" + exe + L"\" --remote-debugging-pipe";
        if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT,
                            nullptr, dir.c_str(), &si.StartupInfo, &pi))
            return false;
        process.h = pi.hProcess;
        CloseHandle(pi.hThread);
        return true;
    }

    unsigned serial = 0, bodyId = 0, fulfillId = 0;
    wstring session, request, playerTarget;
    JsonArray headers;
    bool done = false, applied = false;
    bool wantPlay = false, accepted = false;
    unsigned playId = 0;
    ULONGLONG nextPlay = 0;

    unsigned sendPlay(const wstring& target) {
        // Fixed transport control on the local Desktop player only.
        JsonObject params;
        set(params, L"expression", LR"js((()=>{
   if(location.protocol!=="music-application:")return false;
   const bar=document.querySelector('section[class*="VibePlayerBar_root"]');
   if(!bar)return false;
   for(const b of bar.querySelectorAll("button")){
    const label=b.getAttribute("aria-label");
    if(label==="Пауза"||label==="Pause")return true;
    if((label==="Воспроизведение"||label==="Play")&&!b.disabled&&b.getAttribute("aria-disabled")!=="true"){
     b.click();
     return true;
    }
   }
   return false;
  })())js");
        return send(L"Runtime.evaluate", params, target);
    }

    unsigned send(const wchar_t* action, const JsonObject& params = {}, const wstring& sid = {}) {
        JsonObject message;
        set(message, L"method", action);
        message.SetNamedValue(L"id", JsonValue::CreateNumberValue(++serial));
        message.SetNamedValue(L"params", params);
        if (!sid.empty())
            set(message, L"sessionId", sid);
        auto bytes = winrt::to_string(message.Stringify());
        bytes.push_back(0);
        DWORD written = 0;
        if (!WriteFile(tx.h, bytes.data(), DWORD(bytes.size()), &written, nullptr) || written != bytes.size())
            throw std::runtime_error("pipe");
        return serial;
    }

    void pass(const wstring& id, const wstring& sid) {
        JsonObject p;
        set(p, L"requestId", id);
        send(L"Fetch.continueRequest", p, sid);
    }

    void detach() {
        if (done)
            return;
        if (!request.empty())
            pass(request, session);
        if (!session.empty() && !(applied && wantPlay))
            send(L"Fetch.disable", {}, session);
        send(L"Target.setAutoAttach",
             JsonObject::Parse(LR"({"autoAttach":false,"waitForDebuggerOnStart":false,"flatten":true})"));
        done = true;
    }

    void event(const JsonObject& msg) {
        auto id = msg.GetNamedNumber(L"id", 0);
        if (id) {
            if (id == playId) {
                playId = 0;
                if (msg.HasKey(L"error")) {
                    detach();
                    return;
                }
                auto result = msg.GetNamedObject(L"result");
                accepted = result.GetNamedObject(L"result").GetNamedBoolean(L"value", false);
                if (accepted || result.HasKey(L"exceptionDetails"))
                    detach();
                else
                    nextPlay = GetTickCount64() + 300;
            } else if (id == fulfillId) {
                if (!msg.HasKey(L"error")) {
                    request.clear();
                    applied = true;
                }
                if (applied && wantPlay) {
                    send(L"Fetch.disable", {}, session);
                    nextPlay = GetTickCount64() + 300;
                } else
                    detach();
            } else if (id == bodyId) {
                bodyId = 0;
                wstring data;
                try {
                    data = transform(msg.GetNamedObject(L"result"));
                } catch (...) {
                }
                if (data.empty()) {
                    pass(request, session);
                    request.clear();
                    return;
                }
                JsonObject result;
                set(result, L"requestId", request);
                result.SetNamedValue(L"responseCode", JsonValue::CreateNumberValue(200));
                result.SetNamedValue(L"responseHeaders", headers);
                set(result, L"body", data);
                fulfillId = send(L"Fetch.fulfillRequest", result, session);
            }
            return;
        }
        auto method = text(msg, L"method");
        if (method == L"Target.attachedToTarget") {
            auto p = msg.GetNamedObject(L"params");
            auto sid = text(p, L"sessionId");
            auto info = p.GetNamedObject(L"targetInfo");
            if (session.empty() && page(text(info, L"type"), text(info, L"url"))) {
                session = sid;
                playerTarget = text(info, L"targetId");
                send(
                    L"Fetch.enable",
                    JsonObject::Parse(
                        LR"({"patterns":[{"urlPattern":"https://api.music.yandex.net/account/experiments/details*","requestStage":"Response"}]})"),
                    session);
            }
            if (p.GetNamedBoolean(L"waitingForDebugger", false))
                send(L"Runtime.runIfWaitingForDebugger", {}, sid);
        } else if (method == L"Fetch.requestPaused") {
            auto p = msg.GetNamedObject(L"params");
            auto sid = text(msg, L"sessionId"), rid = text(p, L"requestId");
            if (session != sid || !request.empty() || p.GetNamedNumber(L"responseStatusCode", 0) != 200 ||
                !endpoint(text(p.GetNamedObject(L"request"), L"url"))) {
                pass(rid, sid);
                return;
            }
            request = rid;
            headers = JsonArray{};
            for (auto entry : p.GetNamedArray(L"responseHeaders", JsonArray{})) {
                auto name = services::lower(text(entry.GetObject(), L"name"));
                if (name != L"content-length" && name != L"content-encoding" && name != L"transfer-encoding")
                    headers.Append(entry);
            }
            JsonObject get;
            set(get, L"requestId", rid);
            bodyId = send(L"Fetch.getResponseBody", get, session);
        }
    }

    // Use the original local player target only. The controller supplies no script or data.
    std::string wakeBuffer;

    JsonObject wakeReply(unsigned expected, ULONGLONG until) {
        while (GetTickCount64() < until) {
            auto pos = wakeBuffer.find('\0');
            if (pos != std::string::npos) {
                auto line = wakeBuffer.substr(0, pos);
                wakeBuffer.erase(0, pos + 1);
                if (line.empty())
                    continue;
                auto msg = JsonObject::Parse(winrt::to_hstring(line));
                if (msg.GetNamedNumber(L"id", 0) != expected)
                    continue;
                return msg.GetNamedObject(L"result");
            }
            DWORD count = 0;
            if (!PeekNamedPipe(rx.h, nullptr, 0, nullptr, &count, nullptr))
                break;
            if (!count) {
                Sleep(20);
                continue;
            }
            char block[8192];
            if (!ReadFile(rx.h, block, std::min<DWORD>(sizeof(block), count), &count, nullptr) || !count)
                break;
            wakeBuffer.append(block, count);
            if (wakeBuffer.size() > 1024 * 1024) {
                wakeBuffer.clear();
                break;
            }
        }
        throw std::runtime_error("wake");
    }

    ynison::recovery::DesktopCycle cycle;

    JsonObject probePlayer(const wstring& sid, ULONGLONG until, bool beforePlay, bool allowConnect) {
        JsonObject p;
        static constexpr auto probe = LR"js(((beforePlay,allowConnect)=>{
    if(location.protocol!=="music-application:"||location.hostname!=="desktop"||!navigator.onLine||
       (!beforePlay&&navigator.mediaSession?.playbackState!=="playing"))return false;
    const bar=document.querySelector('section[class*="VibePlayerBar_root"]');
    if(!bar)return false;
    const fiber=Object.getOwnPropertyNames(bar).find(k=>k.startsWith("__reactFiber$"));
    if(!fiber)return false;
    let client;
    for(let node=bar[fiber],i=0;node&&i<160;node=node.return,i++){
     const shared=node.memoizedProps?.value?.shared;
     if(shared instanceof Map&&shared.has("Ynison")){client=shared.get("Ynison");break;}
    }
    const conn=client?.connector;
    const state=client?.stateController?.currentState;
    const own=client?.deviceConfig?.info?.device_id;
    if(!conn||!own||client.isSpectator!==false||(!beforePlay&&state?.player_state?.status?.paused!==false)||
       (state?.active_device_id_optional&&state.active_device_id_optional!==own))return false;
    const phase=conn.state?.connectionState?.value??conn.socketController?.connectionState;
    const socket=conn.socket??conn.socketController?.socket;
    if(beforePlay){
     // Only prepare transport. Never claim an active device or click from a timer.
     if(navigator.mediaSession?.playbackState==="playing")return false;
     if(phase==="CONNECTED")return socket?.readyState!==1||client.isUpdateFullStateCompleted!==true;
     if(phase==="CONNECTING"||socket?.readyState===0)return true;
     if(!allowConnect)return phase==="DISCONNECTED"||phase==="READY_TO_RECONNECT";
    }
    if(phase==="DISCONNECTED"||phase==="READY_TO_RECONNECT"){
     if(typeof conn.connect!=="function"||socket?.readyState===0||socket?.readyState===1)return false;
     conn.connect({});
     return true;
    }
    if(phase!=="CONNECTED"||socket?.readyState!==1||client.isUpdateFullStateCompleted!==true||
       typeof client.interceptActivity!=="function")return false;
    client.interceptActivity("INTERCEPT_IF_NO_ONE_ACTIVE");
    return 2;
   }))js";
        set(p, L"expression",
            wstring(probe) +
                (beforePlay ? (allowConnect ? L"(true,true)" : L"(true,false)") : L"(false,true)"));
        return wakeReply(send(L"Runtime.evaluate", p, sid), until).GetNamedObject(L"result");
    }

    void serviceRequest(HANDLE explicitPlay, HANDLE boundary) {
        if (!cycle.allowed(GetTickCount64(), explicitPlay != nullptr))
            return;
        auto until = GetTickCount64() + 3000;
        JsonObject attach;
        set(attach, L"targetId", playerTarget);
        attach.SetNamedValue(L"flatten", JsonValue::CreateBooleanValue(true));
        auto sid = text(wakeReply(send(L"Target.attachToTarget", attach), until), L"sessionId");
        if (sid.empty())
            return;
        JsonObject release;
        set(release, L"sessionId", sid);
        // A power transition can arrive while waiting for the attach reply.
        if (GetTickCount64() >= until || WaitForSingleObject(boundary, 0) != WAIT_TIMEOUT) {
            send(L"Target.detachFromTarget", release);
            return;
        }
        if (explicitPlay) {
            auto pending = [&] {
                return GetTickCount64() < until && WaitForSingleObject(boundary, 0) == WAIT_TIMEOUT &&
                       WaitForSingleObject(explicitPlay, 0) == WAIT_OBJECT_0;
            };
            try {
                if (cycle.preparePlay(GetTickCount64()))
                    try {
                        // Wait briefly for the initial server snapshot before the first manual
                        // Play. A late paused snapshot can otherwise overwrite local playback.
                        const auto stop = until - 700;
                        bool first = true;
                        while (pending() && GetTickCount64() < stop) {
                            auto reply = probePlayer(sid, stop, true, first);
                            first = false;
                            if (text(reply, L"type") != L"boolean" || !reply.GetNamedBoolean(L"value", false))
                                break;
                            if (WaitForSingleObject(boundary, 150) != WAIT_TIMEOUT)
                                break;
                        }
                    } catch (...) {
                    }
                // Keep the manual control usable if the optional readiness probe failed.
                if (pending()) {
                    ResetEvent(explicitPlay);
                    cycle.playSent();
                    wakeReply(sendPlay(sid), until);
                }
            } catch (...) {
            }
            send(L"Target.detachFromTarget", release);
            return;
        }
        try {
            auto reply = probePlayer(sid, until, false, true);
            if (text(reply, L"type") == L"number" && reply.GetNamedNumber(L"value", 0) == 2)
                cycle.claim(GetTickCount64());
        } catch (...) {
        }
        send(L"Target.detachFromTarget", release);
    }

    void configure(bool tray, const Controller& controller) {
        ULONGLONG nextWindow = 0;
        send(L"Target.setAutoAttach",
             JsonObject::Parse(LR"({"autoAttach":true,"waitForDebuggerOnStart":true,"flatten":true})"));
        std::string input;
        auto until = GetTickCount64() + 45000;
        ULONGLONG settle = 0;
        while (GetTickCount64() < until && WaitForSingleObject(process.h, 0) == WAIT_TIMEOUT) {
            auto now = GetTickCount64();
            if (tray && now >= nextWindow) {
                nextWindow = now + 120;
                auto h = musicbar::launcher::playerWindow();
                DWORD pid = 0;
                if (h && IsWindowVisible(h) && GetWindowThreadProcessId(h, &pid) &&
                    pid == GetProcessId(process.h)) {
                    if (ShowWindowAsync(h, SW_HIDE))
                        tray = false;
                }
            }
            if (done) {
                if (!settle)
                    settle = now + 2000;
                if (!tray || now >= settle)
                    break;
                Sleep(60);
                continue;
            }
            if (nextPlay && !playId && now >= nextPlay) {
                if (!controller.alive()) {
                    detach();
                    break;
                }
                playId = sendPlay(session);
            }
            DWORD count = 0;
            if (!PeekNamedPipe(rx.h, nullptr, 0, nullptr, &count, nullptr))
                break;
            if (!count) {
                Sleep(15);
                continue;
            }
            char block[16384];
            if (!ReadFile(rx.h, block, std::min<DWORD>(sizeof(block), count), &count, nullptr) || !count)
                break;
            input.append(block, count);
            if (input.size() > 8 * 1024 * 1024)
                break;
            for (size_t pos; !done && (pos = input.find('\0')) != std::string::npos;) {
                auto line = input.substr(0, pos);
                input.erase(0, pos + 1);
                if (!line.empty())
                    event(JsonObject::Parse(winrt::to_hstring(line)));
            }
            if (done)
                wakeBuffer = std::move(input);
        }
    }
};

// Keep the original preference key so existing choices survive upgrades.
inline bool optedIn() {
    return musicbar::setting(L"YnisonDesktop532") == L"1";
}

inline bool playAccepted = false;
inline File wakeSignal, playSignal, cycleSignal, helperProcess;
inline std::mutex wakeLock;

inline void powerBoundary() {
    std::lock_guard lock(wakeLock);
    if (wakeSignal.h)
        ResetEvent(wakeSignal.h);
    if (playSignal.h)
        ResetEvent(playSignal.h);
    if (cycleSignal.h)
        SetEvent(cycleSignal.h);
}

inline bool requestPlayerPlay() {
    if (!playSignal.h || !helperProcess.h || !optedIn() ||
        WaitForSingleObject(helperProcess.h, 0) != WAIT_TIMEOUT)
        return false;
    return SetEvent(playSignal.h) != FALSE;
}

inline void cancelPlayerPlay() {
    if (playSignal.h)
        ResetEvent(playSignal.h);
}

inline int keeper(bool tray, bool play, HANDLE wakeEvent, HANDLE playEvent, HANDLE boundary,
                  HANDLE controllerProcess) {
    using namespace musicbar;
    Controller parent{controllerProcess};
    if (!optedIn() || !parent.verify())
        return 2;
    File mutex;
    mutex.h = CreateMutexW(nullptr, FALSE, L"Local\\MusicBar.YnisonDesktop");
    if (!mutex.h || GetLastError() == ERROR_ALREADY_EXISTS || launcher::running())
        return 3;
    auto path = launcher::findPlayer();
    // findPlayer verifies the local file and publisher. The profile validates the payload.
    if (path.empty())
        return 4;
    Desktop client;
    if (!client.launch(path, tray))
        return 5;
    client.wantPlay = play;
    try {
        client.configure(tray, parent);
    } catch (...) {
    }
    try {
        client.detach();
    } catch (...) {
    }
    client.headers = nullptr;
    client.request.clear();
    client.session.clear();
    if (client.applied && !play)
        client.cycle.reset(GetTickCount64());
    if (parent.alive())
        PostMessageW(parent.window, startupResult, GetCurrentProcessId(),
                     client.accepted  ? 2
                     : client.applied ? 1
                                      : 0);
    if (client.applied && wakeEvent && playEvent && boundary && !client.playerTarget.empty()) {
        HANDLE waits[] = {client.process.h, boundary, playEvent, wakeEvent};
        for (;;) {
            DWORD result = WaitForMultipleObjects(4, waits, FALSE, INFINITE);
            if (result == WAIT_OBJECT_0 + 1) {
                client.cycle.reset(GetTickCount64());
                ResetEvent(boundary);
                continue;
            }
            if (result != WAIT_OBJECT_0 + 2 && result != WAIT_OBJECT_0 + 3)
                break;
            HANDLE request = result == WAIT_OBJECT_0 + 2 ? playEvent : nullptr;
            if (parent.alive() && optedIn()) {
                try {
                    client.serviceRequest(request, boundary);
                } catch (...) {
                }
            }
            if (request && WaitForSingleObject(boundary, 0) == WAIT_TIMEOUT)
                ResetEvent(request);
        }
    }
    // Exiting the controller must not close Chromium's inherited pipe.
    WaitForSingleObject(client.process.h, INFINITE);
    return 0;
}
}

namespace musicbar {
inline bool linkedLaunch(bool tray, bool play) {
    using namespace ynison::startup;
    bool running = launcher::sessionProcess || launcher::running();
    auto mode = route(running, ynison::native::enabled, !savedUid.empty(), optedIn());
    if (mode == Route::Existing)
        return true;
    if (mode == Route::Normal)
        return launchNormally(tray);
    auto path = launcher::findPlayer();
    if (path.empty()) {
        notify(ui18::NoVerifiedPlayerFoundOpenIt());
        return false;
    }
    wchar_t file[32768]{};
    DWORD size = GetModuleFileNameW(nullptr, file, 32768);
    if (!size || size >= 32768)
        return false;
    wstring cmd = L"\"" + wstring(file) + L"\" --music-session";
    playAccepted = false;
    if (play)
        cmd += L"-play";
    else if (tray)
        cmd += L"-tray";
    File event, playRequest, boundary;
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    event.h = CreateEventW(&security, FALSE, FALSE, nullptr);
    playRequest.h = CreateEventW(&security, TRUE, FALSE, nullptr);
    boundary.h = CreateEventW(&security, TRUE, FALSE, nullptr);
    File controller;
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &controller.h,
                         PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, TRUE, 0)) {
        notify(ui18::CouldNotStartPlayer());
        return false;
    }
    HANDLE inherited[] = {event.h, playRequest.h, boundary.h, controller.h};
    Attributes attrs;
    if (!event.h || !playRequest.h || !boundary.h || !attrs.init(inherited)) {
        notify(ui18::CouldNotStartPlayer());
        return false;
    }
    cmd += L" --wake=" + std::to_wstring(reinterpret_cast<ULONG_PTR>(event.h)) + L"," +
           std::to_wstring(reinterpret_cast<ULONG_PTR>(playRequest.h)) + L"," +
           std::to_wstring(reinterpret_cast<ULONG_PTR>(boundary.h)) + L"," +
           std::to_wstring(reinterpret_cast<ULONG_PTR>(controller.h));
    STARTUPINFOEXW start{};
    start.StartupInfo.cb = sizeof(start);
    start.lpAttributeList = attrs.list;
    PROCESS_INFORMATION pi{};
    // Reserve monitoring before spawning so timer failure cannot strand a helper.
    if (!SetTimer(owner, launcher::sessionTimer, 250, nullptr)) {
        notify(ui18::CouldNotStartPlayer());
        return false;
    }
    if (!CreateProcessW(file, cmd.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT, nullptr,
                        nullptr, &start.StartupInfo, &pi)) {
        KillTimer(owner, launcher::sessionTimer);
        notify(ui18::CouldNotStartPlayer());
        return false;
    }
    CloseHandle(pi.hThread);
    SetHandleInformation(event.h, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(playRequest.h, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(boundary.h, HANDLE_FLAG_INHERIT, 0);
    playSignal.close();
    playSignal.h = playRequest.h;
    playRequest.h = nullptr;
    helperProcess.close();
    {
        std::lock_guard lock(wakeLock);
        // Zero disables recovery callbacks. Each new helper gets its own request budget.
        ++ynison::native::powerEpoch;
        ynison::native::wakeUntil = 0;
        cycleSignal.close();
        cycleSignal.h = boundary.h;
        boundary.h = nullptr;
        wakeSignal.close();
        wakeSignal.h = event.h;
        event.h = nullptr;
    }
    launcher::sessionProcess = pi.hProcess;
    launcher::sessionUntil = GetTickCount64() + 50000;
    return true;
}

inline bool linkedLaunch(bool tray) {
    return linkedLaunch(tray, false);
}

inline void releaseSessionMonitor() {
    KillTimer(owner, launcher::sessionTimer);
    if (launcher::sessionProcess)
        CloseHandle(launcher::sessionProcess);
    launcher::sessionProcess = nullptr;
}

inline bool sessionResult(WPARAM pid, LPARAM ok) {
    if (ok < 0 || ok > 2 || !launcher::sessionProcess || GetProcessId(launcher::sessionProcess) != pid)
        return false;
    if (ok) {
        ynison::startup::helperProcess.h = launcher::sessionProcess;
        launcher::sessionProcess = nullptr;
    }
    ynison::startup::playAccepted = ok == 2;
    lastStatus = ok ? ui18::LinkedConfigured() : ui18::LinkedFailed();
    if (!ok)
        notify(lastStatus);
    releaseSessionMonitor();
    return ok != 0;
}

inline void watchSession() {
    auto h = launcher::sessionProcess;
    if (!h)
        return;
    DWORD rc = 0;
    bool ended = GetExitCodeProcess(h, &rc) && rc != STILL_ACTIVE;
    if (!ended && GetTickCount64() < launcher::sessionUntil)
        return;
    releaseSessionMonitor();
    if (!ended)
        notify(ui18::LinkedFailed());
    else if (rc != 0 && rc != 3)
        notify(ui18::CouldNotStartPlayer());
}

inline void toggleLinked(HWND h, bool initialOffer = false) {
    bool enable = initialOffer || !ynison::startup::optedIn();
    if (enable) {
        auto result = dialogs::syncPrompt(h);
        if (result == -1) {
            notify(ui18::SyncPromptFailed());
            return;
        }
        if (result != IDOK) {
            if (!initialOffer || result != IDCANCEL)
                return;
            enable = false;
        }
    }
    if (!WritePrivateProfileStringW(L"MusicBar", L"YnisonDesktop532", enable ? L"1" : L"0", ini.c_str())) {
        notify(ui18::CouldNotSaveSetting());
        return;
    }
    if (enable || !initialOffer)
        lastStatus = ui18::LinkedNextStart();
}
}

namespace ynison::native {
inline void signalDesktop(unsigned epoch) {
    using namespace ynison::startup;
    std::lock_guard lock(wakeLock);
    static unsigned lastEpoch = 0, attempts = 0;
    static ULONGLONG lastSignal = 0;
    if (epoch != powerEpoch.load())
        return;
    if (epoch != lastEpoch) {
        attempts = 0;
        lastSignal = 0;
        lastEpoch = epoch;
    }
    auto now = GetTickCount64();
    if (!wakeSignal.h || !optedIn() || epoch != powerEpoch.load() || now >= wakeUntil.load() ||
        attempts >= 3 || (lastSignal && now - lastSignal < 5000))
        return;
    if (SetEvent(wakeSignal.h)) {
        ++attempts;
        lastSignal = now;
    }
}
}
