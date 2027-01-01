#pragma once
#include <cstdlib>
#include <string>
#include <vector>
#include <optional>
#include <algorithm>

namespace mb {
using std::wstring;

struct Song {
    wstring title, artist, album;
};

struct Hit {
    Song song;
    wstring id, albumId;
};

inline bool digits(const wstring& s) {
    return !s.empty() && s.find_first_not_of(L"0123456789") == wstring::npos;
}

inline std::optional<Hit> match(const Song& s, const std::vector<Hit>& hits) {
    std::optional<Hit> found;
    if (s.artist.empty() || s.title.empty())
        return {};
    for (auto& h : hits) {
        if (s.title != h.song.title || s.artist != h.song.artist ||
            (!s.album.empty() && s.album != h.song.album))
            continue;
        if (!digits(h.id) || !digits(h.albumId))
            return {};
        if (found && (found->id != h.id || found->albumId != h.albumId))
            return {};
        found = h;
    }
    return found;
}

inline wstring diff(const Hit& h) {
    if (!digits(h.id) || !digits(h.albumId))
        return {};
    return L"[{\"op\":\"insert\",\"at\":0,\"tracks\":[{\"id\":\"" + h.id + L"\",\"albumId\":\"" + h.albumId +
           L"\"}]}]";
}
}

namespace mb {
inline bool musicName(std::wstring text) {
    auto slash = text.find_last_of(L"/\\");
    if (slash != std::wstring::npos)
        text.erase(0, slash + 1);
    std::wstring key;
    for (auto c : text) {
        if (c == L' ' || c == L'-' || c == L'_' || c == L'.')
            continue;
        if ((c >= L'A' && c <= L'Z') || (c >= L'А' && c <= L'Я'))
            c += 32;
        key += c;
    }
    if (key.ends_with(L"exe"))
        key.resize(key.size() - 3);
    return key == L"yandexmusic" || key == L"яндексмузыка";
}
}

namespace mb {
struct Playlist {
    wstring kind, title;
};

using TrackRef = std::pair<wstring, wstring>;

inline std::optional<Hit> resolve(const Song& song, const std::vector<Hit>& hits,
                                  const std::vector<TrackRef>& refs) {
    std::vector<Hit> confirmed;
    for (auto& h : hits) {
        if (std::find(refs.begin(), refs.end(), TrackRef{h.id, h.albumId}) != refs.end())
            confirmed.push_back(h);
    }
    if (!confirmed.empty())
        return match(song, confirmed);
    return match(song, hits);
}

inline wstring menuText(const wstring& text) {
    wstring out;
    for (auto c : text) {
        if (c == L'&')
            out += L'&';
        out += c < 32 ? L' ' : c;
    }
    return out;
}

inline bool hasPlaylist(const std::vector<Playlist>& list, const wstring& kind) {
    return digits(kind) &&
           std::any_of(list.begin(), list.end(), [&](const auto& p) { return p.kind == kind; });
}
}
