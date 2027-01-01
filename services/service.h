#pragma once
#include "yandex/provider.h"
#include "../browser_audio.h"
#include <cwctype>

namespace services {
using std::wstring;
enum class Provider { Local, Yandex };

struct Capabilities {
    bool ratings = false, playlists = false, snooze = false, waves = false;

    unsigned buttons() const {
        return (ratings ? 8u : 0u) | (snooze ? 16u : 0u) | (playlists ? 32u : 0u);
    }
};

inline wstring lower(wstring id) {
    for (auto& c : id)
        c = std::towlower(c);
    return id;
}

inline bool browser(const wstring& id, const wstring& label = {}) {
    for (auto name : {lower(id), lower(label)}) {
        name.erase(0, name.find_last_of(L"/\\") + 1);
        if (name.ends_with(L".exe"))
            name.resize(name.size() - 4);
        // std::towlower in the default C locale does not fold Cyrillic.
        for (auto& c : name)
            if (c >= L'А' && c <= L'Я')
                c = wchar_t(c + 32);
        if (name == L"яндекс.браузер" || name == L"яндексбраузер" || name == L"yandex.browser" ||
            name == L"yandexbrowser" || name == L"ru.yandex.browser" ||
            name.starts_with(L"ru.yandex.browser."))
            return true;
        if (browser_audio::browser(name) || name == L"308046b0af4a39cb" || name == L"google chrome" ||
            name == L"microsoft edge" || name == L"mozilla firefox" || name == L"яндекс браузер" ||
            name == L"yandex browser" || name == L"brave browser")
            return true;
        for (auto prefix : {L"chrome.", L"msedge.", L"microsoft.microsoftedge", L"mozilla.firefox",
                            L"firefox.", L"yandexbrowser", L"yandex.browser", L"opera.", L"brave.",
                            L"vivaldi.", L"chromium.", L"google.chrome", L"browser."})
            if (name.starts_with(prefix))
                return true;
    }
    return false;
}

inline Provider identify(const wstring& id) {
    return yandex::matches(lower(id)) ? Provider::Yandex : Provider::Local;
}

inline Capabilities capabilities(bool connected, const wstring& id) {
    if (connected && identify(id) == Provider::Yandex)
        return {true, true, true, true};
    return {};
}

inline mb::Song librarySong(bool active, const wstring& id, const mb::Song& song) {
    if (!active || identify(id) != Provider::Yandex)
        return {};
    return song;
}

inline bool playerSource(const wstring& id, const wstring& label = {}) {
    return !id.empty() && !browser(id, label);
}

inline int priority(const wstring& id, const wstring& preferred, bool playing, bool current) {
    if (id.empty() || (!preferred.empty() && id != preferred))
        return -1;
    return (playing ? 4 : 0) + (current ? 2 : 0) + 1;
}
}
