#pragma once
#include <string_view>

namespace ynison::startup {
enum class Route { Existing, Normal, Linked };

inline Route route(bool running, bool native, bool linked, bool consent) {
    if (running)
        return Route::Existing;
    return native && linked && consent ? Route::Linked : Route::Normal;
}

inline bool needsSyncOffer(bool nativeMode, bool account, std::wstring_view preference) {
    return nativeMode && account && preference.empty();
}

inline bool knownGroup(std::wstring_view group) {
    return group == L"default" || group == L"on" || group == L"off";
}

inline bool endpoint(std::wstring_view url) {
    constexpr std::wstring_view path = L"https://api.music.yandex.net/account/experiments/details";
    return url.starts_with(path) && (url.size() == path.size() || url[path.size()] == L'?');
}

inline bool page(std::wstring_view type, std::wstring_view url) {
    return type == L"page" &&
           (url.empty() || url == L"about:blank" || url.starts_with(L"music-application://"));
}
}
