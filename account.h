#include "resource_ids.h"
#pragma once
#include "oauth.h"

namespace musicbar {
void offerPlayerSync();

struct QueueView {
    std::vector<wstring> titles;
    wstring status;
};

inline QueueView queueView;
inline unsigned queueSerial = 0;

void clearUpcoming() {
    ++queueSerial;
    queueView = {};
}

const std::vector<wstring>& upcomingTitles() {
    return queueView.titles;
}

const wstring& upcomingStatus() {
    return queueView.status;
}

struct Reply {
    std::optional<QueueView> upcoming;
    unsigned serial = 0;
    wstring message, uid, name, selected;
    std::vector<mb::Playlist> lists;
    mb::Song song;
    mb::Client::State state;
    unsigned stamp = 0;
    int rate = 0, interval = 0;
    bool sweep = false, remote = false;
    int remoteMode = -1;
    bool silentLoad = false, newConnection = false, connected = false, automatic = false, success = false,
         dialog = false;
};

inline mb::Inbox<Reply> replies;
wstring user, account, lastStatus;
std::vector<mb::Playlist> playlists;
mb::Song confirmed;

services::Capabilities features(const wstring& id) {
    return services::capabilities(!user.empty(), id);
}

wstring lastSource;
int pending = 0, waveMode = 0;

bool marked(const std::wstring& title, const std::wstring& artist, const std::wstring& album) {
    return !title.empty() && confirmed.title == title && confirmed.artist == artist &&
           confirmed.album == album;
}

INT_PTR CALLBACK tokenProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INITDIALOG) {
        musicbar::dialogs::attach(h, IDD_MB_ACCOUNT);

        SetWindowLongPtrW(h, DWLP_USER, l);
        SendDlgItemMessageW(h, IDC_MB_TOKEN, EM_SETLIMITTEXT, 8192, 0);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDC_MB_BROWSER) {
        static constexpr wchar_t loginUrl[] =
            L"https://oauth.yandex.ru/authorize?response_type=token&client_id=23cabbbdc6cd418abb4b39c32c41195d";
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(h, L"open", loginUrl, nullptr, nullptr, SW_SHOWNORMAL)) <=
            32)
            musicbar::dialogs::message(h, ui18::CouldNotOpenTheBrowser(), L"MusicBar", MB_OK);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDOK) {
        auto secret = reinterpret_cast<mb::Secret*>(GetWindowLongPtrW(h, DWLP_USER));
        wchar_t input[8193]{};
        GetDlgItemTextW(h, IDC_MB_TOKEN, input, 8193);
        auto token = oauth::extract(input);
        if (!token.empty())
            wmemcpy_s(secret->value, 1201, token.data(), token.size());
        SecureZeroMemory(input, sizeof(input));
        if (token.empty()) {
            musicbar::dialogs::message(h, ui18::MissingToken(), L"MusicBar", MB_OK);
            return TRUE;
        }
        SetDlgItemTextW(h, IDC_MB_TOKEN, L"");
        EndDialog(h, IDOK);
        return TRUE;
    }
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        SetDlgItemTextW(h, IDC_MB_TOKEN, L"");
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

mb::Song visible;
int vote = 0;

int rating() {
    return vote;
}

unsigned generation = 0, revision = 0;
bool checking = false;

bool same(const mb::Song& a, const mb::Song& b) {
    return a.title == b.title && a.artist == b.artist && a.album == b.album;
}

mb::Song currentSong() {
    auto snap = media_session::Get();
    return services::librarySong(snap.active, snap.appId, {snap.title, snap.artist, snap.album});
}

void scheduleCheck(bool reset) {
    ++generation;
    KillTimer(owner, 42);
    if (reset) {
        confirmed = {};
        vote = 0;
    }
    if (!user.empty() && !visible.title.empty())
        SetTimer(owner, 42, 850, nullptr);
}

void playbackResumed();

void trackChanged() {
    auto snap = media_session::Get();
    static bool wasPlaying = false;
    bool playing =
        snap.active && snap.playing && services::identify(snap.appId) == services::Provider::Yandex;
    if (playing && !wasPlaying)
        playbackResumed();
    wasPlaying = playing;
    const bool changed = lastSource != snap.appId;
    if (changed) {
        waveMode = 0;
    }
    lastSource = snap.appId;
    auto s = services::librarySong(snap.active, snap.appId, {snap.title, snap.artist, snap.album});
    if (changed || !same(s, visible)) {
        clearUpcoming();
        visible = s;
        scheduleCheck(true);
    }
    syncKeys();
}

void checkLater() {
    KillTimer(owner, 42);
    if (user.empty() || visible.title.empty() || !same(visible, currentSong()))
        return;
    if (checking || busy) {
        SetTimer(owner, 42, 600, nullptr);
        return;
    }
    checking = true;
    runWorker([song = visible, uid = user, k = kind, stamp = generation, rev = revision,
               epoch = ynison::native::powerEpoch.load()] {
        auto r = std::make_unique<Reply>();
        r->automatic = true;
        r->stamp = stamp;
        r->song = song;
        try {
            Apartment apartment;
            mb::Secret token;
            token.read();
            mb::Client api(token);
            if (api.uid == uid && same(song, currentSong())) {
                auto hit = ynison::native::resolve(token, song, uid, epoch);
                if (same(song, currentSong()))
                    api.saveSong(song, k, false, r->state, 3, rev, 0, hit);
            }
        } catch (...) {
        }
        replies.postOrDefer(std::move(r), [] { return PostMessageW(owner, done, 0, 0); });
    });
}
enum class Job { Connect, Refresh, Check, Add, Like, Dislike, Timed };

int pendingAction() {
    return busy && features(lastSource).buttons() ? pending : 0;
}

int lastWave() {
    return waveMode;
}

void launch(Job job, bool silent = false, int interval = 0) {
    if (busy) {
        notify(ui18::RequestAlreadyInProgress());
        return;
    }
    auto token = std::make_shared<mb::Secret>();
    const bool load = job == Job::Connect || job == Job::Refresh;
    if (job == Job::Connect &&
        DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_MB_ACCOUNT), owner, tokenProc,
                        reinterpret_cast<LPARAM>(token.get())) != IDOK)
        return;
    if (mb::stopping || !IsWindow(owner) || busy)
        return;
    mb::Song song;
    if (!load) {
        if (user.empty() || ((job == Job::Check || job == Job::Add) && !mb::hasPlaylist(playlists, kind))) {
            notify(ui18::ChoosePlaylistHint());
            return;
        }
        song = currentSong();
        if (song.title.empty()) {
            notify(ui18::NoTrackFromTheConnectedService());
            return;
        }
        ++generation;
    }
    pending = job == Job::Like ? 1 : job == Job::Timed || job == Job::Dislike ? 2 : job == Job::Add ? 3 : 0;
    busy = true;
    if (!silent)
        notify(load ? ui18::LoadingPlaylists() : job == Job::Check ? ui18::Checking() : ui18::Saving());
    runWorker([job, token, load, song, silent, interval, uid = user, k = kind, stamp = generation]() mutable {
        auto r = std::make_unique<Reply>();
        r->silentLoad = load && silent;
        r->dialog = load && !silent;
        r->stamp = stamp;
        if (!load)
            r->song = song;
        try {
            Apartment apartment;
            if (job != Job::Connect)
                token->read();
            mb::Client api(*token);
            if (load) {
                r->lists = api.playlists();
                r->name = api.name;
                r->uid = api.uid;
                r->selected = setting((L"Playlist_" + api.uid).c_str());
                if (!mb::hasPlaylist(r->lists, r->selected))
                    r->selected.clear();
                r->message = ui18::AccountPrefix() + api.name + ui18::PlaylistCount() +
                             std::to_wstring(r->lists.size());
                if (job == Job::Connect) {
                    token->save(api.uid);
                    r->newConnection = true;
                }
                r->connected = true;
            } else {
                if (api.uid != uid)
                    throw wstring(ui18::AccountChangedRefreshTheList());
                if (!same(song, currentSong()))
                    throw wstring(ui18::TrackChanged());
                r->interval = interval;
                r->rate = job == Job::Like ? 1 : job == Job::Dislike ? 2 : job == Job::Timed ? 4 : 0;
                auto hit = ynison::native::resolve(*token, song, uid);
                if (!same(song, currentSong()))
                    throw wstring(ui18::TrackChanged());
                r->message = api.saveSong(song, k, job == Job::Add, r->state, r->rate, 0, interval, hit);
                r->success = true;
            }
        } catch (const wstring& e) {
            r->message = e;
        } catch (...) {
            r->message = ui18::NetworkOrApiResponseError();
        }
        token.reset();
        replies.postOrDefer(std::move(r), [] { return PostMessageW(owner, done, 0, 0); });
    });
}

wstring savedUid;

void expireTimers(wstring only = {}) {
    if (busy) {
        if (!only.empty())
            notify(ui18::RequestAlreadyInProgress());
        return;
    }
    auto uid = user.empty() ? savedUid : user;
    if (uid.empty())
        return;
    mb::timed::Entries entries;
    try {
        entries = mb::timed::read(uid);
    } catch (const wstring& error) {
        notify(error);
        return;
    }
    if (!only.empty()) {
        if (!entries.contains(only))
            return;
        auto entry = entries.at(only);
        entry.until = 0;
        entries = {{only, entry}};
    }
    auto now = mb::timed::now();
    if (std::none_of(entries.begin(), entries.end(),
                     [now](const auto& pair) { return pair.second.until <= now; }))
        return;
    busy = true;
    runWorker([uid, entries = std::move(entries), manual = !only.empty()] {
        auto r = std::make_unique<Reply>();
        r->sweep = true;
        try {
            Apartment apartment;
            mb::Secret token;
            token.read();
            mb::Client api(token);
            if (api.uid != uid)
                throw wstring(ui18::AccountChanged());
            api.expire(entries);
            r->success = true;
            if (manual)
                r->message = ui18::TemporaryDislikeRemoved();
        } catch (...) {
            r->message = manual ? ui18::CouldNotRemoveDislike() : ui18::DislikeRemovalPostponed();
        }
        replies.postOrDefer(std::move(r), [] { return PostMessageW(owner, done, 0, 0); });
    });
}

void snooze() {
    launch(Job::Timed, false, 7);
}

void receive(Reply& r) {
    if (r.upcoming) {
        busy = false;
        if (r.serial == queueSerial) {
            if (same(r.song, currentSong()))
                queueView = std::move(*r.upcoming);
            else
                clearUpcoming();
            refresh();
        }
        return;
    }
    if (r.remote) {
        busy = false;
        if (!r.song.title.empty() && !same(r.song, currentSong())) {
            lastStatus = ui18::TrackChanged();
            notify(lastStatus);
            refresh();
            return;
        }
        if (r.remoteMode >= 0)
            waveMode = r.remoteMode;
        lastStatus = r.message;
        if (r.dialog)
            dialogs::message(owner, r.message.c_str(), L"MusicBar", MB_OK);
        else
            notify(r.message);
        refresh();
        return;
    }
    if (r.sweep) {
        busy = false;
        if (r.success) {
            ++revision;
            scheduleCheck(false);
        }
        if (!r.message.empty()) {
            lastStatus = r.message;
            notify(lastStatus);
        }
        return;
    }
    if (r.automatic) {
        checking = false;
        if (r.stamp == generation && same(r.song, currentSong())) {
            confirmed = r.state.present ? r.song : mb::Song{};
            vote = r.state.like ? 1 : r.state.dislike ? 2 : 0;
            refresh();
        }
        return;
    }
    int action = pending;
    pending = 0;
    busy = false;
    if (!r.song.title.empty() && (r.stamp != generation || !same(r.song, currentSong()))) {
        ++revision;
        scheduleCheck(false);
        refresh();
        return;
    }
    if (r.success && action == 3 && r.state.present && r.state.added) {
        flash(3);
        for (auto& list : playlists)
            if (list.kind == kind)
                r.message = ui18::SavedTo() + list.title;
    }
    if (r.success && r.rate == 4 && r.interval && r.state.dislike) {
        flash(2);
        if (r.interval == 7)
            r.message = ui18::SnoozedFor7Days();
    }
    if (r.connected) {
        savedUid = user = r.uid;
        account = r.name;
        kind = r.selected;
        playlists = std::move(r.lists);
        visible = currentSong();
        ++revision;
        scheduleCheck(true);
        syncKeys();
        refresh();
    } else if (!r.song.title.empty()) {
        ++revision;
        if (same(r.song, currentSong())) {
            if (r.rate) {
                if (r.success)
                    vote = r.state.like ? 1 : r.state.dislike ? 2 : 0;
                if (r.state.skip)
                    media_session::Send(media_session::Command::Next);
            } else if (r.success)
                confirmed = r.state.present ? r.song : mb::Song{};
        }
        scheduleCheck(false);
    }
    lastStatus = r.message;
    if (!r.silentLoad)
        notify(lastStatus);
    if (r.connected)
        expireTimers();
    if (r.newConnection) {
        offerPlayerSync();
        return;
    }
    if (r.dialog)
        musicbar::dialogs::message(owner, lastStatus.c_str(), L"MusicBar", MB_OK | MB_SETFOREGROUND);
}

void rateTrack(bool negative) {
    launch(negative ? Job::Dislike : Job::Like);
}

void addTrack() {
    launch(Job::Add);
}

void playlistMenu(HMENU root) {
    UINT flags = MF_STRING | (busy ? MF_GRAYED : 0);
    auto sub = CreatePopupMenu();
    AppendMenuW(sub, flags, 11, ui18::RefreshList());
    AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
    for (size_t i = 0; i < playlists.size() && i < 50000; i++) {
        auto& p = playlists[i];
        AppendMenuW(sub, flags | (kind == p.kind ? MF_CHECKED : 0), IDM_MB_PLAYLIST + i,
                    mb::menuText(p.title).c_str());
    }
    auto label =
        account.empty() ? wstring(ui18::Playlists()) : ui18::PlaylistsPrefix() + mb::menuText(account);
    AppendMenuW(root, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), label.c_str());
}

void accountChoice(int id) {
    if (busy)
        return;
    if (id == 10)
        launch(Job::Connect);
    if (id == 11)
        launch(Job::Refresh);
    if (id == 12)
        launch(Job::Check);
    if (id == 13 && musicbar::dialogs::message(owner, ui18::DeleteTheSavedMusicbarTokenFrom(), L"MusicBar",
                                               MB_YESNO | MB_DEFBUTTON2) == IDYES) {
        if (!CredDeleteW(mb::target, CRED_TYPE_GENERIC, 0) && GetLastError() != ERROR_NOT_FOUND) {
            musicbar::dialogs::message(owner, ui18::CouldNotDeleteToken(), L"MusicBar", MB_OK);
            return;
        }
        waveMode = 0;
        WritePrivateProfileStringW(L"MusicBar", L"YnisonDesktop532", nullptr, ini.c_str());
        account.clear();
        user.clear();
        savedUid.clear();
        kind.clear();
        playlists.clear();
        confirmed = {};
        lastStatus.clear();
        ++revision;
        scheduleCheck(true);
        syncKeys();
        refresh();
    }
    if (id >= IDM_MB_PLAYLIST && size_t(id - IDM_MB_PLAYLIST) < playlists.size()) {
        auto& p = playlists[id - IDM_MB_PLAYLIST];
        kind = p.kind;
        ++revision;
        scheduleCheck(true);
        if (!WritePrivateProfileStringW(L"MusicBar", (L"Playlist_" + user).c_str(), kind.c_str(),
                                        ini.c_str()))
            musicbar::dialogs::message(owner, ui18::SelectionWillLastUntilExit(), L"MusicBar", MB_OK);
        lastStatus = ui18::Selected() + p.title;
        notify(lastStatus);
    }
}

void restore() {
    PCREDENTIALW c = nullptr;
    if (CredReadW(mb::target, CRED_TYPE_GENERIC, 0, &c)) {
        if (c->CredentialBlob)
            SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
        if (c->UserName && mb::digits(c->UserName))
            savedUid = c->UserName;
        CredFree(c);
        launch(Job::Refresh, true);
    }
}
}
