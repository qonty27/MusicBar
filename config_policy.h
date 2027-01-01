#pragma once
#include <string>

namespace mb::config {
enum class Mode { Legacy, Portable, User };

constexpr Mode choose(bool installed, bool portable, bool writable) {
    return installed || !writable ? Mode::User : portable ? Mode::Portable : Mode::Legacy;
}

inline std::wstring command(const std::wstring& exe) {
    return L"\"" + exe + L"\"";
}
}
