#pragma once
#include "../../core.h"

namespace services::yandex {
inline bool matches(const std::wstring& key) {
    if (mb::musicName(key) || key == L"ru.yandex.desktop.music" || key == L"ru.yandex.music.desktop" ||
        key == L"yandex.music.desktop" || key == L"ru.yandex.music" || key == L"com.yandex.music" ||
        key == L"com.squirrel.yandexmusic.yandexmusic")
        return true;
    return false;
}

// Keep versions, punctuation and artist order significant. Fold case and
// whitespace only for lookup, never for deciding if playback has changed.
inline std::wstring normalized(const std::wstring& text) {
    std::wstring out;
    bool space = false;
    for (auto c : text) {
        if (c == L' ' || c == L'\t' || c == 0xa0 || c == 0x202f) {
            space = !out.empty();
            continue;
        }
        if (space)
            out += L' ';
        space = false;
        if ((c >= L'A' && c <= L'Z') || (c >= L'А' && c <= L'Я'))
            c += 32;
        if (c == L'Ё')
            c = L'ё';
        out += c;
    }
    return out;
}

inline mb::Song normalized(const mb::Song& song) {
    return {normalized(song.title), normalized(song.artist), normalized(song.album)};
}
}
