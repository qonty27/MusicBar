#pragma once
#include "../services/service.h"

namespace ynison {
enum class Mode { TrackId, Normal, Discover, ByTrack, Playlist };

struct Local {
    std::wstring source;
    mb::Song song;
    bool playing;
};

inline bool matches(const Local& now, const Local& before, const std::wstring& title, bool paused) {
    return !before.source.empty() && now.source == before.source &&
           services::identify(now.source) == services::Provider::Yandex && now.playing != paused &&
           !title.empty() && !now.song.title.empty() &&
           services::yandex::normalized(now.song.title) == services::yandex::normalized(title);
}

inline bool unchanged(const Local& now, const Local& before, const std::wstring& title, bool paused) {
    return matches(now, before, title, paused) && before.playing == now.playing &&
           before.song.title == now.song.title && before.song.artist == now.song.artist &&
           before.song.album == now.song.album;
}

inline bool observed(const Local& now, const Local& before, const std::wstring& title) {
    return matches(now, before, title, false) &&
           (!before.playing ||
            services::yandex::normalized(now.song.title) != services::yandex::normalized(before.song.title));
}
}

namespace ynison {
struct Snapshot {
    std::wstring device, id, album, title, entity, type, version;
    bool paused{};
    unsigned index{};
    bool operator==(const Snapshot&) const = default;
};

inline std::vector<std::wstring> seeds(Mode mode, const std::wstring& id) {
    switch (mode) {
    case Mode::Normal:
        return {L"user:onyourwave"};
    case Mode::Discover:
        return {L"user:onyourwave", L"settingDiversity:discover"};
    case Mode::ByTrack:
        if (mb::digits(id) && id.size() <= 24)
            return {L"track:" + id};
        break;
    default:
        break;
    }
    return {};
}

inline std::wstring differences(const Snapshot& a, const Snapshot& b, const std::wstring& first,
                                const std::wstring& entity, bool playlist) {
    std::wstring fields;
    if (a.device.empty() || b.device != a.device)
        fields += L" Desktop";
    if (b.version.empty() || b.version == L"0" || b.version == a.version)
        fields += L" version";
    if (b.type != (playlist ? L"PLAYLIST" : L"RADIO") && b.type != (playlist ? L"2" : L"4"))
        fields += L" entityType";
    if (b.entity != entity)
        fields += L" entityId";
    if (b.id != first)
        fields += L" track";
    if (b.index)
        fields += L" index";
    if (b.paused)
        fields += L" paused";
    return fields;
}

inline bool confirmed(const Snapshot& a, const Snapshot& b, const std::wstring& first,
                      const std::wstring& entity, bool playlist) {
    return differences(a, b, first, entity, playlist).empty();
}
}
