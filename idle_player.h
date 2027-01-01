#pragma once
#include "idle.h"

namespace musicbar {
namespace cold {
constexpr UINT_PTR timer = 45;
inline ULONGLONG deadline = 0, ready = 0;
inline bool waitingForPlay = false, playerPlay = false;
inline bool invoked = false, addressed = false;
inline wstring selected;

inline void finish() {
    if (playerPlay)
        ynison::startup::cancelPlayerPlay();
    waitingForPlay = playerPlay = false;
    selected.clear();
    KillTimer(owner, timer);
    deadline = 0;
}

inline void tick() {
    if (!deadline)
        return;
    auto now = GetTickCount64();
    auto snap = media_session::Get();
    if (!selected.empty()) {
        if (selected != appId) {
            finish();
            return;
        }
        auto action =
            idle::selectedPlayer(selected, snap.appId, snap.playing, snap.canPlayPause, now >= deadline);
        if (action == idle::Action::Wait)
            return;
        if (action == idle::Action::Session)
            media_session::Send(media_session::Command::StartPlayback);
        else if (now >= deadline && !snap.playing)
            notify(ui18::PressPlayInThePlayer());
        finish();
        return;
    }
    if (waitingForPlay) {
        if (snap.playing) {
            finish();
            return;
        }
        if (launcher::sessionProcess && now < deadline)
            return;
        if (ynison::startup::playAccepted) {
            if (ready != 0) {
                ready = 0;
                deadline = now + 6000;
            }
            if (now < deadline)
                return;
        }
        finish();
        notify(ui18::PressPlayInThePlayer());
        return;
    }
    if (!snap.appId.empty() && services::identify(snap.appId) != services::Provider::Yandex) {
        finish();
        return;
    }
    if (playerPlay) {
        if (snap.playing) {
            finish();
            return;
        }
        if (now >= deadline) {
            finish();
            notify(ui18::PressPlayInThePlayer());
            return;
        }
        if (now >= ready) {
            media_session::RefreshSessions();
            ready = now + 1200;
        }
        return;
    }
    bool usable = snap.active && snap.canPlayPause;
    if (!addressed && idle::needsPlayerPlay(snap.playing, usable, invoked, now >= deadline) &&
        ynison::startup::requestPlayerPlay()) {
        playerPlay = true;
        ready = now + 500;
        deadline = now + 7000;
        return;
    }
    HWND h =
        now >= ready && !snap.playing && (!invoked || now >= deadline) ? launcher::playerWindow() : nullptr;
    switch (idle::choose(snap.playing, usable, h != nullptr, invoked, now >= deadline)) {
    case idle::Action::Finished:
        finish();
        break;
    case idle::Action::Session:
        invoked = true;
        media_session::Send(media_session::Command::StartPlayback);
        deadline = now + 3500;
        break;
    case idle::Action::Invoke:
    case idle::Action::Open:
        if (h && !addressed && (!remote::enabled || user.empty() || !invoked) &&
            launcher::mainWindow(h, true)) {
            addressed = true;
            invoked = true;
            deadline = now + 3000;
            PostMessageW(h, WM_APPCOMMAND, reinterpret_cast<WPARAM>(h),
                         MAKELPARAM(0, APPCOMMAND_MEDIA_PLAY | FAPPCOMMAND_KEY));
            break;
        }
        finish();
        notify(h ? ui18::PressPlayInThePlayer() : ui18::OpenThePlayer());
        break;
    case idle::Action::Wait:
        break;
    }
}
}

bool canResumeLinked(const std::wstring& source) {
    using namespace ynison::startup;
    return GetTickCount64() < ynison::native::wakeUntil.load() &&
           services::identify(source) == services::Provider::Yandex && (appId.empty() || appId == source) &&
           helperProcess.h && playSignal.h && WaitForSingleObject(helperProcess.h, 0) == WAIT_TIMEOUT &&
           optedIn();
}

void playIdle() {
    if (cold::deadline)
        return;
    if (!yandexTarget()) {
        if (appId.empty() || services::browser(appId, setting(L"PlayerLabel"))) {
            openPlayer();
            return;
        }
        if (!registeredPlayer(appId, true)) {
            notify(ui18::OpenPlayerManually());
            return;
        }
        cold::selected = appId;
        cold::deadline = GetTickCount64() + 10000;
        if (!SetTimer(owner, cold::timer, 300, nullptr)) {
            cold::finish();
            notify(ui18::PressPlayInThePlayer());
        }
        return;
    }
    stopStartupWatch();
    bool running = launcher::running();
    if (!running && !launcher::sessionProcess) {
        if (!linkedLaunch(trayLaunch || (!savedUid.empty() && remote::enabled), true))
            return;
        cold::waitingForPlay = launcher::sessionProcess != nullptr;
    }
    auto now = GetTickCount64();
    cold::invoked = false;
    cold::addressed = false;
    cold::ready = now + (running ? 0 : launcher::sessionProcess ? 8500 : 3000);
    cold::deadline = now + (launcher::sessionProcess ? 51000 : 10000);
    if (!SetTimer(owner, cold::timer, 300, nullptr)) {
        cold::finish();
        notify(ui18::PressPlayInThePlayer());
        return;
    }
    notify(ui18::StartingPlayback());
    cold::tick();
}
}
