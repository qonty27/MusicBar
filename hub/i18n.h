#pragma once
#include <atomic>
#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

namespace ui18 {
enum class LanguageId { Russian, English };
inline std::atomic<LanguageId> active{LanguageId::Russian};

inline int preference(std::wstring_view code) {
    return code == L"ru" ? 1 : code == L"en" ? 2 : 0;
}

inline void select(std::wstring_view code, bool russianUI = false) {
    const auto choice = preference(code);
    active.store(choice == 1 || (!choice && russianUI) ? LanguageId::Russian : LanguageId::English,
                 std::memory_order_relaxed);
}

inline bool english() {
    return active.load(std::memory_order_relaxed) == LanguageId::English;
}

using Label = const wchar_t* (*)();
// Resolve strings at use time, including labels kept in static menu tables.
#define MB_TEXT(key, ru, en)                                                                                 \
    inline const wchar_t* key() {                                                                            \
        return english() ? en : ru;                                                                          \
    }
#include "translations.inc"
#undef MB_TEXT
std::wstring format(std::wstring_view pattern,
                    std::initializer_list<std::pair<std::wstring_view, std::wstring_view>> args);
}
