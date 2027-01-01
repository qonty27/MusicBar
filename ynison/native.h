#pragma once
#include "queue.h"

namespace ynison::native {
inline bool enabled = false;
// Invalidate commands waiting for the worker lock or for a slow HTTP response.
inline std::atomic_uint powerEpoch{0};
inline std::mutex guard;
inline std::atomic_ullong wakeUntil{0};
void signalDesktop(unsigned epoch);

inline Local local() {
    auto s = media_session::Get();
    return {s.active ? s.appId : L"", {s.title, s.artist, s.album}, s.playing};
}

inline void verify(const Local& before, const Snapshot& snap) {
    if (!unchanged(local(), before, snap.title, snap.paused))
        throw wstring(ui18::TrackChanged());
}

inline Snapshot read(const mb::Secret& token, const Local& before, const wstring& uid,
                     JsonObject* queueOut = nullptr, unsigned wakeEpoch = 0) {
    Session connection(token);
    Session::IdleCallback idle;
    if (wakeEpoch && before.playing && GetTickCount64() < wakeUntil.load()) {
        idle = [&] {
            if (!mb::stopping && wakeEpoch == powerEpoch.load() && GetTickCount64() < wakeUntil.load() &&
                unchanged(local(), before, before.song.title, false))
                signalDesktop(wakeEpoch);
        };
    }
    auto s = connection.initial(queueOut, idle);
    verify(before, s);
    // Serialize access to this binding with guard, including background checks.
    static wstring account, target;
    if (account == uid && !target.empty() && target != s.device)
        throw wstring(ui18::RemoteOther());
    account = uid;
    target = s.device;
    return s;
}

inline std::optional<mb::Hit> resolve(const mb::Secret& token, const mb::Song& song, const wstring& uid,
                                      unsigned wakeEpoch = 0) {
    if (!enabled)
        return {};
    std::lock_guard lock(guard);
    auto before = local();
    if (before.song.title != song.title || before.song.artist != song.artist ||
        before.song.album != song.album)
        throw wstring(ui18::TrackChanged());
    try {
        if (wakeEpoch && wakeEpoch != powerEpoch.load())
            throw wstring(ui18::TrackChanged());
        if (services::identify(before.source) != services::Provider::Yandex)
            wakeEpoch = 0;
        auto snap = read(token, before, uid, nullptr, wakeEpoch);
        if (!snap.album.empty())
            return mb::Hit{song, snap.id, snap.album};
    } catch (const Inactive&) {
        return {};
    } catch (const wstring& why) {
        if (why != ui18::RemoteInactive() && why != ui18::RemoteUnavailable())
            throw;
    }
    return {};
}

inline Snapshot command(Mode mode, const wstring& uid, const wstring& kind, const Local& before,
                        unsigned epoch) {
    try {
        std::lock_guard lock(guard);
        if (epoch != powerEpoch.load())
            throw wstring(ui18::TrackChanged());
        mb::Secret token;
        token.read();
        mb::Client api(token);
        if (api.uid != uid)
            throw wstring(ui18::AccountChanged());
        auto first = read(token, before, uid, nullptr, epoch);
        if (mode == Mode::TrackId)
            return first;
        auto queue = prepare(api, mode, kind, first);
        // New session after HTTP preparation, so queued frames cannot predate the build.
        Session finalSession(token);
        if (finalSession.initial() != first)
            throw wstring(ui18::TrackChanged());
        auto data = encode(queue, finalSession.id);
        verify(before, first);
        if (epoch != powerEpoch.load() || mb::stopping)
            throw wstring(ui18::RequestCanceled());
        finalSession.state->send(data);
        return awaitQueue(finalSession, first, queue);
    } catch (const Inactive& e) {
        throw e.report.message();
    } catch (const wstring&) {
        throw;
    } catch (...) {
        throw wstring(ui18::RemoteFailed());
    }
}
}
