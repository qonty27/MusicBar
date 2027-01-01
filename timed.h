#pragma once
#include "core.h"
#include <chrono>
#include <map>

namespace mb::timed {
using Seconds = long long;

inline Seconds now() {
    using namespace std::chrono;
    return floor<seconds>(system_clock::now()).time_since_epoch().count();
}

// Positive intervals are days, negative intervals are calendar months.
inline Seconds deadline(Seconds start, int interval) {
    using namespace std::chrono;
    if (interval > 0)
        return start + 86400LL * interval;
    sys_seconds instant{seconds{start}};
    auto date = floor<days>(instant);
    auto target = year_month_day{date} + months{-interval};
    if (!target.ok())
        target = year_month_day{target.year() / target.month() / last};
    return (sys_days{target} + (instant - date)).time_since_epoch().count();
}

struct Entry {
    Seconds until;
    wstring stamp, title;
};

using Entries = std::map<wstring, Entry>;

inline std::vector<wstring> orderedIds(const Entries& entries) {
    std::vector<wstring> ids;
    ids.reserve(entries.size());
    for (const auto& item : entries)
        ids.push_back(item.first);
    std::stable_sort(ids.begin(), ids.end(),
                     [&](const auto& a, const auto& b) { return entries.at(a).until < entries.at(b).until; });
    return ids;
}

inline constexpr int pageSize = 7;

inline int lastPage(size_t size) {
    return size ? int((size - 1) / pageSize) : 0;
}

inline wstring encode(const Entry& e) {
    return std::to_wstring(e.until) + L"|" + e.stamp + L"|" + e.title;
}

inline std::optional<Entry> decode(const wstring& s) {
    auto a = s.find(L'|');
    if (a == wstring::npos || a > 12 || !digits(s.substr(0, a)))
        return {};
    auto b = s.find(L'|', a + 1);
    if (b == wstring::npos)
        return {};
    auto when = std::stoll(s.substr(0, a));
    if (!when)
        return {};
    return Entry{when, s.substr(a + 1, b - a - 1), s.substr(b + 1)};
}
enum class Action { Keep, Forget, Remove };

inline Action decide(const Entry& e, Seconds time, const std::optional<wstring>& stamp) {
    if (time < e.until)
        return Action::Keep;
    if (!stamp || *stamp != e.stamp)
        return Action::Forget;
    return Action::Remove;
}
}
