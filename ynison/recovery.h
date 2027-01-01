#pragma once
#include "recovery_policy.h"
#include <winrt/Windows.Networking.Connectivity.h>

namespace musicbar::recovery {
using ynison::recovery::Result;
using Network = winrt::Windows::Networking::Connectivity::NetworkInformation;
constexpr UINT changed = WM_APP + 66, completed = WM_APP + 67;
constexpr UINT_PTR timer = 49;
inline ynison::recovery::Plan plan;
inline ynison::recovery::Wake wake;
inline winrt::event_token subscription{};
inline bool subscribed = false, suspended = false, inFlight = false, restoring = false;
inline wstring expectedUser;

struct Check {
    unsigned ticket;
    Result result = Result::Retry;
    ynison::Local before;
    wstring error;
};

inline mb::Inbox<Check> results;

inline void cancel() {
    KillTimer(owner, timer);
    plan.cancel();
    restoring = false;
    expectedUser.clear();
}

inline bool allowed() {
    return !suspended && !mb::stopping && ynison::native::enabled && !savedUid.empty() &&
           ynison::startup::optedIn();
}

inline void start() {
    cancel();
    if (!allowed())
        return;
    expectedUser = savedUid;
    plan.start(GetTickCount64());
    if (!SetTimer(owner, timer, 1000, nullptr))
        cancel();
}

inline void linked() {
    if (!allowed())
        return;
    auto local = ynison::native::local();
    wake.linked(GetTickCount64(),
                local.playing && services::identify(local.source) == services::Provider::Yandex);
    ynison::native::wakeUntil = wake.until;
    start();
}

inline void listen() {
    if (!ynison::native::enabled)
        return;
    try {
        subscription = Network::NetworkStatusChanged([h = owner](auto const&) noexcept {
            if (!mb::stopping)
                PostMessageW(h, changed, 0, 0);
        });
        subscribed = true;
    } catch (...) { /* Wake and failed requests can still trigger recovery. */
    }
}

inline void shutdown() {
    cancel();
    results.close();
    if (subscribed) {
        try {
            Network::NetworkStatusChanged(subscription);
        } catch (...) {
        }
        subscribed = false;
    }
}

inline bool transient(const wstring& error) {
    return error == ui18::RemoteUnavailable() || error == ui18::YnisonTransportClosed() ||
           error == ui18::YnisonWaitExpired() || error == ui18::RemoteFailed() ||
           error == ui18::YandexDidNotRespond() || error == ui18::NetworkOrApiResponseError();
}

inline void finish() {
    auto r = results.take();
    if (!r)
        return;
    inFlight = false;
    if (r->ticket != plan.generation)
        return;
    if (!allowed() || user != expectedUser || plan.expired(GetTickCount64())) {
        cancel();
        return;
    }
    auto now = GetTickCount64();
    auto current = ynison::native::local();
    if (wake.active(now) && r->error == ui18::TrackChanged())
        r->result = Result::Retry;
    if (current.source != r->before.source || current.playing != r->before.playing ||
        !same(current.song, r->before.song)) {
        if (!wake.active(now) || r->result == Result::Stop) {
            cancel();
            return;
        }
        // Discard the stale read. Never replay a command against the new track.
        r->result = Result::Retry;
        r->error = ui18::TrackChanged();
    }
    if (r->result == Result::Stop) {
        lastStatus = r->error;
        refresh();
        cancel();
        return;
    }
    if (plan.finish(now, r->ticket, r->result)) {
        lastStatus = ui18::RecoveryVerified();
        ++revision;
        scheduleCheck(false);
        refresh();
    } else if (!plan.expires && !r->error.empty()) {
        lastStatus = r->error;
        refresh();
    }
    if (!plan.expires)
        cancel();
}

inline void tick() {
    auto now = GetTickCount64();
    if (!plan.expires || plan.expired(now) || !allowed() || expectedUser != savedUid) {
        cancel();
        return;
    }
    if (!plan.ready(now) || inFlight || busy || checking || launcher::sessionProcess || cold::deadline)
        return;
    // A failed offline startup can leave only the saved account available.
    if (user.empty()) {
        if (restoring) {
            restoring = false;
            plan.finish(now, plan.generation, Result::Retry);
            if (!plan.expires)
                cancel();
            return;
        }
        restoring = true;
        launch(Job::Refresh, true);
        return;
    }
    if (user != expectedUser) {
        cancel();
        return;
    }
    auto before = ynison::native::local();
    if (before.source.empty() || before.song.title.empty()) {
        if (wake.scan(now))
            media_session::RefreshSessions();
        return;
    }
    if (services::identify(before.source) != services::Provider::Yandex) {
        cancel();
        return;
    }
    // A tray launch can precede the first Play by hours. Do not occupy the
    // command lock waiting for a remote session while the local player is idle.
    if (wake.waitingForPlayback && !before.playing)
        return;
    inFlight = true;
    runWorker([before, uid = user, ticket = plan.generation, epoch = ynison::native::powerEpoch.load()] {
        auto r = std::make_unique<Check>();
        r->ticket = ticket;
        r->before = before;
        try {
            Apartment apartment;
            // This probe can request a wake reconnect but never prepares or sends a queue.
            ynison::native::command(ynison::Mode::TrackId, uid, L"0", before, epoch);
            r->result = Result::Verified;
        } catch (const wstring& why) {
            r->error = why;
            if (!transient(why) && why != ui18::DesktopOffline() && why != ui18::RemoteInactive())
                r->result = Result::Stop;
        } catch (...) {
            r->error = ui18::RemoteUnavailable();
        }
        results.post(std::move(r), [] { return PostMessageW(owner, completed, 0, 0); });
    });
}
}
