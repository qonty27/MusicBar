#pragma once
#include <string>
#include <string_view>

namespace mb::utf16 {
inline bool splits(std::wstring_view s, size_t n) {
    return n && n < s.size() && s[n - 1] >= 0xd800 && s[n - 1] <= 0xdbff && s[n] >= 0xdc00 && s[n] <= 0xdfff;
}

inline size_t next(std::wstring_view s, size_t at) {
    return at + 1 + size_t(splits(s, at + 1));
}

inline std::wstring capped(std::wstring_view s, size_t limit) {
    return std::wstring(s.substr(0, limit - size_t(splits(s, limit))));
}

template <class Fits> std::wstring ellipsis(std::wstring_view s, Fits fits) {
    size_t lo = 0, hi = s.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo + 1) / 2;
        const size_t cut = mid - size_t(splits(s, mid));
        if (fits(std::wstring(s.substr(0, cut)) + L"\x2026"))
            lo = mid;
        else
            hi = mid - 1;
    }
    if (splits(s, lo))
        --lo;
    while (lo && s[lo - 1] == L' ')
        --lo;
    return std::wstring(s.substr(0, lo)) + L"\x2026";
}
}
