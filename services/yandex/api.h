#pragma once
#include <mutex>
#include <wincred.h>
#include <chrono>
#include <unordered_set>
#include <cstring>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <winrt/Windows.Web.Http.Headers.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Storage.Streams.h>
#include "provider.h"
#include "../../timed_store.h"

namespace mb {
using namespace winrt;
using namespace Windows::Data::Json;
using namespace winrt::Windows::Web::Http;
using Windows::Foundation::Uri;

inline wstring str(hstring const& h) {
    return h.c_str();
}

inline wstring field(JsonObject const& o, const wchar_t* key) {
    auto v = o.GetNamedValue(key);
    return v.ValueType() == JsonValueType::String ? str(v.GetString()) : str(v.Stringify());
}

inline wstring escape(wstring const& s) {
    return str(Uri::EscapeComponent(s));
}

constexpr auto target = L"MusicBar.Yandex";

struct Secret {
    wchar_t value[1201]{};

    ~Secret() {
        SecureZeroMemory(value, sizeof(value));
    }

    void read() {
        PCREDENTIALW c = nullptr;
        if (!CredReadW(target, CRED_TYPE_GENERIC, 0, &c))
            throw wstring(ui18::ConnectAnAccountInSettingsServices());
        if (c->CredentialBlob && c->CredentialBlobSize && c->CredentialBlobSize < sizeof(value) &&
            c->CredentialBlobSize % 2 == 0)
            memcpy(value, c->CredentialBlob, c->CredentialBlobSize);
        if (c->CredentialBlob)
            SecureZeroMemory(c->CredentialBlob, c->CredentialBlobSize);
        CredFree(c);
        if (!*value)
            throw wstring(ui18::ReplaceTheToken());
    }

    void save(const wstring& uid) {
        CREDENTIALW c{};
        c.Type = CRED_TYPE_GENERIC;
        c.Persist = CRED_PERSIST_LOCAL_MACHINE;
        c.TargetName = const_cast<wchar_t*>(target);
        c.UserName = const_cast<wchar_t*>(uid.c_str());
        c.CredentialBlob = reinterpret_cast<LPBYTE>(value);
        c.CredentialBlobSize = DWORD(wcslen(value) * sizeof(wchar_t));
        if (!CredWriteW(&c, 0))
            throw wstring(ui18::WindowsCouldNotSaveTheToken());
    }
};
}

#include "../../http_limits.h"

namespace mb {
struct Client {
    HttpClient client{nullptr};
    wstring uid, name;

    explicit Client(const Secret& secret) {
        Filters::HttpBaseProtocolFilter filter;
        filter.AllowAutoRedirect(false);
        filter.CacheControl().ReadBehavior(Filters::HttpCacheReadBehavior::MostRecent);
        filter.CacheControl().WriteBehavior(Filters::HttpCacheWriteBehavior::NoCache);
        client = HttpClient(filter);
        auto headers = client.DefaultRequestHeaders();
        headers.Authorization(Headers::HttpCredentialsHeaderValue(L"OAuth", secret.value));
        headers.TryAppendWithoutValidation(
            L"X-Yandex-Music-Device",
            L"os=Windows; os_version=11; manufacturer=MusicBar; model=MusicBar; clid=; device_id=musicbar; uuid=musicbar");
        auto account = request(L"/account/status").GetObject().GetNamedObject(L"account");
        uid = field(account, L"uid");
        if (!digits(uid))
            throw wstring(ui18::CouldNotIdentifyTheAccount());
        name = str(account.GetNamedString(L"displayName", L""));
        if (name.empty())
            name = uid;
    }

    IJsonValue request(wstring path, wstring body = L"") {
        Uri url(L"https://api.music.yandex.net" + path);
        return readJson(client, url, body, 8u * 1024 * 1024, 12000).GetNamedValue(L"result");
    }

    JsonObject newWave(const JsonObject& body) {
        return readJson(client, Uri(L"https://api.music.yandex.net/rotor/session/new"), str(body.Stringify()),
                        8 * 1024 * 1024, 12000, true)
            .GetNamedObject(L"result");
    }

    std::vector<Playlist> playlists() {
        auto items = request(L"/users/" + uid + L"/playlists/list").GetArray();
        std::vector<Playlist> result;
        for (auto item : items) {
            auto p = item.GetObject();
            if (!p.HasKey(L"kind") || !p.HasKey(L"title"))
                continue;
            if (p.HasKey(L"uid") && field(p, L"uid") != uid)
                continue;
            if (p.HasKey(L"owner") && p.GetNamedValue(L"owner").ValueType() == JsonValueType::Object) {
                auto owner = p.GetNamedObject(L"owner");
                if (owner.HasKey(L"uid") && field(owner, L"uid") != uid)
                    continue;
            }
            auto k = field(p, L"kind");
            if (digits(k))
                result.push_back({k, str(p.GetNamedString(L"title"))});
        }
        return result;
    }

    std::vector<TrackRef> queues() {
        std::vector<TrackRef> refs;
        auto list = request(L"/queues").GetObject().GetNamedArray(L"queues");
        if (list.Size() > 5)
            return refs;
        for (auto item : list) {
            auto id = str(item.GetObject().GetNamedString(L"id"));
            if (id.empty() ||
                id.find_first_not_of(L"0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_") !=
                    wstring::npos)
                continue;
            auto q = request(L"/queues/" + id).GetObject();
            auto entries = q.GetNamedArray(L"tracks");
            double index = q.GetNamedNumber(L"currentIndex", -1);
            if (index < 0 || index >= entries.Size())
                continue;
            auto t = entries.GetObjectAt(unsigned(index));
            if (t.HasKey(L"id") && t.HasKey(L"albumId"))
                refs.emplace_back(field(t, L"id"), field(t, L"albumId"));
        }
        return refs;
    }

    struct State {
        wstring trackId;
        bool added = false, present = false, like = false, dislike = false, skip = false;
    };

    // Only the single background reader uses these caches. Mutations always read fresh state.
    struct IdCache {
        wstring key;
        unsigned revision = 0;
        ULONGLONG until = 0;
        std::unordered_set<wstring> ids;

        bool current(const wstring& k, unsigned rev) const {
            return key == k && revision == rev && GetTickCount64() < until;
        }

        void fill(const wstring& k, unsigned rev, const JsonArray& tracks) {
            until = 0;
            ids.clear();
            for (auto item : tracks)
                ids.insert(field(item.GetObject(), L"id"));
            key = k;
            revision = rev;
            until = GetTickCount64() + 90000;
        }
    };

    bool reaction(const wstring& id, bool negative, bool toggle, unsigned revision = 0) {
        auto path = L"/users/" + uid + (negative ? L"/dislikes/tracks" : L"/likes/tracks");
        static IdCache reactions[2];
        auto& cache = reactions[negative ? 1 : 0];
        if (!toggle && cache.current(path, revision))
            return cache.ids.contains(id);
        auto data = request(path).GetObject().GetNamedObject(L"library").GetNamedArray(L"tracks");
        if (!toggle) {
            cache.fill(path, revision, data);
            return cache.ids.contains(id);
        }
        bool current = false;
        for (auto item : data)
            if (field(item.GetObject(), L"id") == id) {
                current = true;
                break;
            }

        auto reply = request(path + (current ? L"/remove" : L"/add-multiple"), L"track-ids=" + id);
        if (reply.ValueType() != JsonValueType::Object || !reply.GetObject().HasKey(L"revision"))
            throw wstring(ui18::RatingNotConfirmed());
        return !current;
    }

    // Scheduled removals never use the toggle or the search endpoint.
    using Marks = std::map<wstring, wstring>;

    wstring dislikePath() const {
        return L"/users/" + uid + L"/dislikes/tracks";
    }

    Marks marks() {
        Marks found;
        auto list = request(dislikePath()).GetObject().GetNamedObject(L"library").GetNamedArray(L"tracks");
        for (auto item : list) {
            auto o = item.GetObject();
            auto id = field(o, L"id");
            found[id] = o.HasKey(L"timestamp") ? field(o, L"timestamp") : L"";
        }
        return found;
    }

    void setDislike(const wstring& id, bool enable) {
        if (!digits(id))
            throw wstring(ui18::InvalidTrack());
        auto reply = request(dislikePath() + (enable ? L"/add-multiple" : L"/remove"), L"track-ids=" + id);
        if (reply.ValueType() != JsonValueType::Object || !reply.GetObject().HasKey(L"revision"))
            throw wstring(ui18::RatingNotConfirmed());
    }

    void expire(const timed::Entries& entries) {
        auto current = marks();
        int count = 0;
        for (auto& [id, e] : entries) {
            auto it = current.find(id);
            std::optional<wstring> stamp;
            if (it != current.end())
                stamp = it->second;
            auto action = timed::decide(e, timed::now(), stamp);
            if (action == timed::Action::Keep)
                continue;
            if (action == timed::Action::Remove)
                setDislike(id, false);
            timed::erase(uid, id);
            if (++count == 10)
                break;
        }
    }

    wstring timedRating(const Hit& hit, int interval, State& state) {
        auto id = hit.id;
        auto entries = timed::read(uid);
        auto current = marks();
        bool exists = current.contains(id);
        bool ours = entries.contains(id) && exists && entries.at(id).stamp == current.at(id);
        if (!interval) {
            if (entries.contains(id))
                timed::erase(uid, id);
            if (!exists)
                setDislike(id, true);
            state.dislike = true;
            state.skip = !exists;
            return ui18::DislikePermanently();
        }
        if (exists && !ours)
            throw wstring(ui18::AlreadyDislikedPermanently());
        timed::Entry entry{timed::deadline(timed::now(), interval), exists ? current.at(id) : L"",
                           (hit.song.artist + L" — " + hit.song.title).substr(0, 240)};
        timed::save(uid, id, entry);
        if (!exists) {
            try {
                setDislike(id, true);
            } catch (...) {
                timed::erase(uid, id);
                throw;
            }
            try {
                auto updated = marks();
                if (!updated.contains(id))
                    throw wstring(ui18::RatingNotVisibleYet());
                entry.stamp = updated.at(id);
                timed::save(uid, id, entry);
            } catch (...) {
                // Leave the provisional record in place if rollback also fails.
                try {
                    setDislike(id, false);
                    timed::erase(uid, id);
                } catch (...) {
                    throw wstring(ui18::CheckTheDislikeInYandexMusic());
                }
                throw wstring(ui18::CouldNotConfirmDurationDislikeRemoved());
            }
        }
        state.dislike = true;
        state.skip = !exists;
        return ours ? ui18::DislikeDurationChanged() : ui18::TemporaryDislikeApplied();
    }

    std::optional<Hit> lookup(const Song& s, wstring& error) {
        // Cache only unambiguous catalog matches. A queue match is device-dependent.
        struct Entry {
            wstring account;
            Song song;
            Hit hit;
            ULONGLONG until;
        };

        static std::mutex lock;
        static std::vector<Entry> cache;
        {
            std::lock_guard guard(lock);
            for (auto& e : cache)
                if (e.account == uid && e.until > GetTickCount64() && s.title == e.song.title &&
                    s.artist == e.song.artist && s.album == e.song.album)
                    return e.hit;
        }
        auto fail = [&](const wchar_t* msg) -> std::optional<Hit> {
            error = msg;
            return {};
        };
        auto tracks = request(L"/search?type=track&page=0&text=" + escape(s.artist + L" " + s.title))
                          .GetObject()
                          .GetNamedObject(L"tracks");
        if (!tracks.HasKey(L"results"))
            return fail(ui18::TrackNotFound());
        std::vector<Hit> hits;
        for (auto v : tracks.GetNamedArray(L"results")) {
            auto t = v.GetObject();
            wstring artists;
            for (auto a : t.GetNamedArray(L"artists")) {
                if (!artists.empty())
                    artists += L", ";
                artists += str(a.GetObject().GetNamedString(L"name"));
            }
            auto title = str(t.GetNamedString(L"title"));
            auto version = str(t.GetNamedString(L"version", L""));
            if (!version.empty())
                title += L" (" + version + L")";
            for (auto a : t.GetNamedArray(L"albums")) {
                auto album = a.GetObject();
                hits.push_back({{title, artists, str(album.GetNamedString(L"title"))},
                                field(t, L"id"),
                                field(album, L"id")});
            }
        }
        auto query = services::yandex::normalized(s);
        if (query.title.empty() || query.artist.empty())
            return fail(ui18::MissingTrackInformation());
        for (auto& hit : hits)
            hit.song = services::yandex::normalized(hit.song);
        std::vector<TrackRef> refs;
        // Narrow the catalog before consulting other devices.
        hits.erase(std::remove_if(hits.begin(), hits.end(),
                                  [&](const Hit& item) {
                                      return item.song.title != query.title ||
                                             item.song.artist != query.artist ||
                                             (!query.album.empty() && query.album != item.song.album);
                                  }),
                   hits.end());
        if (hits.empty())
            return fail(ui18::NoMatches());
        if (auto exact = match(query, hits)) {
            std::lock_guard guard(lock);
            if (cache.size() >= 64)
                cache.erase(cache.begin());
            exact->song = s;
            cache.push_back({uid, s, *exact, GetTickCount64() + 600000});
            return exact;
        }
        try {
            refs = queues();
        } catch (...) {
            return fail(ui18::CouldNotCheckTheQueue());
        }
        auto h = resolve(query, hits, refs);
        if (!h)
            return fail(ui18::NoUniqueMatch());
        h->song = s;
        return h;
    }

    wstring saveSong(Song const& s, const wstring& kind, bool write, State& state, int rate,
                     unsigned revision = 0, int interval = 0, std::optional<Hit> verified = {}) {
        wstring error;
        auto h = verified ? verified : lookup(s, error);
        if (!h)
            return error;
        state.trackId = h->id;
        if (rate == 5)
            return L"";
        if (rate == 4)
            return timedRating(*h, interval, state);
        if (rate == 1 || rate == 2) {
            bool negative = rate == 2;
            bool enabled = reaction(h->id, negative, true);
            if (negative || enabled)
                timed::erase(uid, h->id);
            state.skip = negative && enabled;
            state.like = !negative && enabled;
            state.dislike = negative && enabled;
            return !enabled ? ui18::RatingRemoved() : negative ? ui18::Disliked() : ui18::Liked();
        }
        if (rate == 3) {
            try {
                state.like = reaction(h->id, false, false, revision);
            } catch (...) {
            }
            try {
                state.dislike = reaction(h->id, true, false, revision);
            } catch (...) {
            }
        }
        if (!digits(kind))
            return ui18::ChooseAPlaylist();
        auto& present = state.present;
        auto path = L"/users/" + uid + L"/playlists/" + kind;
        static IdCache tracksCache;
        if (rate == 3 && tracksCache.current(path, revision)) {
            present = tracksCache.ids.contains(h->id);
            return {};
        }
        auto p = request(path).GetObject();
        if (p.HasKey(L"kind") && field(p, L"kind") != kind)
            return ui18::PlaylistChanged();
        if (p.HasKey(L"owner") && field(p.GetNamedObject(L"owner"), L"uid") != uid)
            return ui18::DifferentOwner();
        if (rate == 3) {
            tracksCache.fill(path, revision, p.GetNamedArray(L"tracks"));
            present = tracksCache.ids.contains(h->id);
            return {};
        }
        auto contains = [&](JsonObject const& list) {
            for (auto item : list.GetNamedArray(L"tracks"))
                if (field(item.GetObject(), L"id") == h->id)
                    return true;
            return false;
        };
        if (contains(p)) {
            present = true;
            return ui18::AlreadyInPlaylist();
        }
        if (!write)
            return ui18::TrackIsNotInPlaylist();
        auto rev = field(p, L"revision");
        if (!digits(rev))
            return ui18::UnknownPlaylistVersion();
        auto result =
            request(path + L"/change", L"kind=" + kind + L"&revision=" + rev + L"&diff=" + escape(diff(*h)))
                .GetObject();
        if (!result.HasKey(L"tracks"))
            result = request(path).GetObject();
        state.added = present = contains(result);
        return present ? ui18::AddedPrefix() + s.title : ui18::CouldNotConfirmTheChange();
    }
};
}
