#pragma once
#include "model.h"

namespace musicbar::remote {
using ynison::Mode;
inline bool enabled = false;

inline ynison::Local local() {
    auto s = media_session::Get();
    return {s.active ? s.appId : L"", {s.title, s.artist, s.album}, s.playing};
}

inline void observe(Reply& r, Mode mode, const ynison::Local& before, const wstring& title) {
    auto until = GetTickCount64() + 8000;
    while (!mb::stopping && GetTickCount64() < until) {
        auto now = local();
        if (!now.source.empty() && now.source != before.source)
            break;
        if (ynison::observed(now, before, title)) {
            r.song = now.song;
            r.message = mode == Mode::Playlist ? ui18::PlaylistStarted() : ui18::WaveStarted();
            r.remoteMode = mode == Mode::Playlist ? 0 : int(mode);
            return;
        }
        Sleep(150);
    }
    r.message = ui18::RemoteServerOnly();
}

inline void start(Mode mode, wstring playlist = L"0") {
    if (!enabled) {
        notify(ui18::RemoteUnavailable());
        return;
    }
    if (busy) {
        notify(ui18::RequestAlreadyInProgress());
        return;
    }
    auto before = local();
    if (!mb::digits(user) || user.size() > 24 || before.song.title.empty() ||
        services::identify(before.source) != services::Provider::Yandex) {
        if (mode == Mode::TrackId) {
            lastStatus = ui18::PlayerSyncNeedsTrack();
            notify(lastStatus);
        } else
            notify(ui18::NoTrackFromTheConnectedService());
        return;
    }
    if (mode == Mode::Playlist && (!mb::hasPlaylist(playlists, playlist) || playlist.size() > 24)) {
        notify(ui18::ChooseAPlaylist());
        return;
    }
    if (mode != Mode::TrackId) {
        waveMode = 0;
    }
    busy = true;
    notify(mode == Mode::TrackId    ? ui18::Checking()
           : mode == Mode::Playlist ? ui18::StartingPlaylist()
                                    : ui18::StartingWave());
    runWorker([mode, before, uid = user, playlist, epoch = ynison::native::powerEpoch.load()] {
        auto r = std::make_unique<Reply>();
        r->remote = true;
        try {
            Apartment apt;
            auto snap = ynison::native::command(mode, uid, playlist, before, epoch);
            if (mode == Mode::TrackId) {
                r->song = before.song;
                r->message = epoch == ynison::native::powerEpoch.load() ? ui18::PlayerSyncVerified()
                                                                        : ui18::RequestCanceled();
            } else
                observe(*r, mode, before, snap.title);
        } catch (const wstring& why) {
            r->message = why;
        } catch (...) {
            r->message = ui18::RemoteUnavailable();
        }
        replies.postOrDefer(std::move(r), [] { return PostMessageW(owner, done, 0, 0); });
    });
}
}

namespace musicbar {
bool requestUpcoming() {
    if (busy) {
        notify(ui18::RequestAlreadyInProgress());
        return false;
    }
    auto before = remote::local();
    if (!ynison::native::enabled || user.empty() || before.song.title.empty() ||
        services::identify(before.source) != services::Provider::Yandex) {
        notify(ui18::RemoteUnavailable());
        return false;
    }
    clearUpcoming();
    queueView.status = ui18::QueueLoading();
    busy = true;
    runWorker([before, uid = user, serial = queueSerial, epoch = ynison::native::powerEpoch.load()] {
        auto r = std::make_unique<Reply>();
        r->song = before.song;
        r->serial = serial;
        auto& view = r->upcoming.emplace();
        try {
            Apartment apartment;
            std::lock_guard lock(ynison::native::guard);
            mb::Secret token;
            token.read();
            mb::Client api(token);
            if (api.uid != uid)
                throw wstring(ui18::AccountChanged());
            ynison::native::JsonObject q{nullptr};
            auto snap = ynison::native::read(token, before, uid, &q);
            if (epoch != ynison::native::powerEpoch.load())
                throw wstring(ui18::RequestCanceled());
            view.titles = ynison::native::upcoming(q, snap.index);
            if (view.titles.empty())
                view.status = ui18::QueueEmpty();
        } catch (const ynison::native::Inactive& e) {
            view.status = e.report.message();
        } catch (const wstring& why) {
            view.status = why;
        } catch (...) {
            view.status = ui18::RemoteUnavailable();
        }
        replies.postOrDefer(std::move(r), [] { return PostMessageW(owner, done, 0, 0); });
    });
    return true;
}
}
