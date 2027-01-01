#pragma once
#include <string_view>
#include <algorithm>

namespace oauth {
using View = std::wstring_view;

inline bool valid(View value) {
    return !value.empty() && value.size() <= 1200 &&
           value.find_first_not_of(
               L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~+/=") == View::npos;
}

inline View extract(View input) {
    if (valid(input))
        return input;
    constexpr View prefix = L"https://music.yandex.ru/#";
    if (!input.starts_with(prefix))
        return {};
    input.remove_prefix(prefix.size());
    View token;
    while (!input.empty()) {
        auto end = input.find(L'&');
        auto part = input.substr(0, end);
        if (part.starts_with(L"error="))
            return {};
        if (part.starts_with(L"access_token=")) {
            if (!token.empty())
                return {};
            token = part.substr(13);
            if (!valid(token))
                return {};
        }
        if (end == View::npos)
            break;
        input.remove_prefix(end + 1);
    }
    return token;
}
}
