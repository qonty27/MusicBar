#pragma once
#include "socket.h"

namespace ynison::native {
struct Prepared {
    JsonObject queue;
    wstring first, entity;
    bool playlist{};
    int duration{};
};

inline void number(const JsonObject& o, const wchar_t* name, double n) {
    o.SetNamedValue(name, JsonValue::CreateNumberValue(n));
}

template <class Api> Prepared prepare(Api& api, Mode mode, const wstring& kind, const Snapshot& before) {
    Prepared out;
    out.playlist = mode == Mode::Playlist;
    JsonObject source, options, wave, container, repeat;
    JsonArray sources, items, recommended, tracks;
    wstring batch;
    number(source, L"key", 1);
    if (out.playlist) {
        check(mb::digits(kind) && kind.size() <= 24);
        auto list = api.request(L"/users/" + api.uid + L"/playlists/" + kind).GetObject();
        check(value(list, L"kind") == kind && value(object(list, L"owner"), L"uid") == api.uid);
        tracks = list.GetNamedArray(L"tracks");
        check(list.GetNamedNumber(L"trackCount", tracks.Size()) == tracks.Size());
        out.entity = api.uid + L":" + kind;
        JsonObject library, id;
        put(id, L"id", out.entity);
        library.SetNamedValue(L"playlistId", id);
        source.SetNamedValue(L"phonotekaSource", library);
    } else {
        JsonArray seed;
        auto parts = seeds(mode, before.id);
        check(!parts.empty());
        for (auto& x : parts)
            seed.Append(JsonValue::CreateStringValue(x));
        out.entity = parts.front();
        JsonObject body, session, adding, radio;
        body.SetNamedValue(L"seeds", seed);
        body.SetNamedValue(L"queue", JsonArray{});
        body.SetNamedValue(L"includeTracksInResponse", JsonValue::CreateBooleanValue(true));
        auto data = api.newWave(body);
        auto sid = mb::str(data.GetNamedString(L"radioSessionId"));
        check(!sid.empty());
        batch = value(data, L"batch_id");
        tracks = data.GetNamedArray(L"sequence");
        put(session, L"sessionId", sid);
        session.SetNamedValue(L"seeds", seed);
        options.SetNamedValue(L"waveEntityOptional", session);
        put(radio, L"sessionId", sid);
        adding.SetNamedValue(L"radioOptions", radio);
        out.queue.SetNamedValue(L"addingOptionsOptional", adding);
        source.SetNamedValue(L"waveSource", JsonObject{});
    }
    check(tracks.Size() > 0 && tracks.Size() <= 5000);
    for (auto row : tracks) {
        auto entry = row.GetObject();
        auto t = object(entry, L"track");
        if (!t.GetNamedBoolean(L"available", true))
            continue;
        auto id = value(t, L"id"), title = value(t, L"title");
        check(mb::digits(id) && id.size() <= 24 && !title.empty());
        JsonObject item, info;
        put(item, L"playableId", id);
        put(item, L"playableType", L"TRACK");
        put(item, L"title", title);
        auto albums = t.GetNamedArray(L"albums", JsonArray{});
        auto album = value(entry, L"album_id");
        if (!mb::digits(album) && albums.Size())
            album = value(albums.GetObjectAt(0), L"id");
        if (mb::digits(album))
            put(item, L"albumIdOptional", album);
        auto cover = value(t, L"cover_uri");
        if (!cover.empty())
            put(item, L"coverUrlOptional", cover);
        number(info, L"trackSourceKey", 1);
        if (!batch.empty())
            put(info, L"batchIdOptional", batch);
        item.SetNamedValue(L"trackInfo", info);
        if (out.first.empty()) {
            out.first = id;
            auto duration = t.GetNamedNumber(L"durationMs", 0);
            check(duration > 0 && duration < 2147483647);
            out.duration = int(duration);
        } else if (!out.playlist)
            recommended.Append(item);
        if (out.playlist || items.Size() < 2)
            items.Append(item);
    }
    check(!out.first.empty());
    sources.Append(source);
    options.SetNamedValue(L"trackSources", sources);
    wave.SetNamedValue(L"entityOptions", options);
    if (recommended.Size())
        wave.SetNamedValue(L"recommendedPlayableList", recommended);
    number(wave, L"livePlayableIndex", out.playlist ? items.Size() : 1);
    container.SetNamedValue(L"waveQueue", wave);
    out.queue.SetNamedValue(L"queue", container);
    put(out.queue, L"entityId", out.entity);
    put(out.queue, L"entityType", out.playlist ? L"PLAYLIST" : L"RADIO");
    put(repeat, L"repeatMode", L"NONE");
    out.queue.SetNamedValue(L"options", repeat);
    out.queue.SetNamedValue(L"playableList", items);
    // Unshuffled playback starts at the protobuf default index (zero).
    // A present, empty Shuffle describes no valid order for a non-empty queue.
    return out;
}

inline wstring encode(const Prepared& prepared, const wstring& remote) {
    JsonObject request, update, player, status, version;
    auto now = std::to_wstring(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::system_clock::now().time_since_epoch())
                                   .count());
    std::random_device random;
    auto revision = std::uniform_int_distribution<unsigned long long>(1, 999999999999999999ULL)(random);
    put(version, L"deviceId", remote);
    put(version, L"timestampMs", now);
    put(version, L"version", std::to_wstring(revision));
    prepared.queue.SetNamedValue(L"version", version);
    status.SetNamedValue(L"version", version);
    put(status, L"durationMs", std::to_wstring(prepared.duration));
    // As in the SDK, omit the default false value of paused.
    number(status, L"playbackSpeed", 1);
    player.SetNamedValue(L"status", status);
    player.SetNamedValue(L"playerQueue", prepared.queue);
    update.SetNamedValue(L"playerState", player);
    request.SetNamedValue(L"updatePlayerState", update);
    put(request, L"rid", uuid());
    put(request, L"playerActionTimestampMs", now);
    return mb::str(request.Stringify());
}

// Read-only after send. Acknowledgements and intermediate frames are not failures.
template <class Channel>
Snapshot awaitQueue(Channel& channel, const Snapshot& before, const Prepared& expected) {
    auto end = GetTickCount64() + 10000;
    try {
        while (!mb::stopping && GetTickCount64() < end) {
            auto frame = channel.state->read(end);
            auto update = frame;
            if (frame.HasKey(key(frame, L"update_full_state")))
                update = object(frame, L"update_full_state");
            auto active = value(update, L"active_device_id_optional");
            if (!active.empty() && active != before.device)
                throw wstring(ui18::RemoteOther());
            auto next = decode(frame);
            if (!next)
                continue;
            if (differences(before, *next, expected.first, expected.entity, expected.playlist).empty())
                return *next;
        }
    } catch (const wstring& failure) {
        if (failure != ui18::YnisonWaitExpired())
            throw;
    } catch (...) {
        throw wstring(ui18::YnisonBadFrame());
    }
    throw wstring(mb::stopping ? ui18::RequestCanceled() : ui18::RemoteUnconfirmed());
}
}
