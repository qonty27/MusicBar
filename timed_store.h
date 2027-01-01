#pragma once
#include "timed.h"

namespace mb::timed {
inline wstring path(const wstring& uid) {
    if (!digits(uid))
        throw wstring(ui18::UnknownAccount());
    return L"Software\\MusicBar\\TimedDislikes\\" + uid;
}

inline void save(const wstring& uid, const wstring& id, const Entry& entry) {
    auto value = encode(entry);
    if (!digits(id) || value.size() >= 2048 ||
        RegSetKeyValueW(HKEY_CURRENT_USER, path(uid).c_str(), id.c_str(), REG_SZ, value.c_str(),
                        DWORD((value.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS)
        throw wstring(ui18::CouldNotSaveDislikeDuration());
}

inline void erase(const wstring& uid, const wstring& id) {
    auto rc = RegDeleteKeyValueW(HKEY_CURRENT_USER, path(uid).c_str(), id.c_str());
    if (rc != ERROR_SUCCESS && rc != ERROR_FILE_NOT_FOUND && rc != ERROR_PATH_NOT_FOUND)
        throw wstring(ui18::CouldNotDeleteDislikeTimer());
}

inline Entries read(const wstring& uid) {
    Entries entries;
    if (uid.empty())
        return entries;
    HKEY key{};
    auto rc = RegOpenKeyExW(HKEY_CURRENT_USER, path(uid).c_str(), 0, KEY_QUERY_VALUE, &key);
    if (rc == ERROR_FILE_NOT_FOUND || rc == ERROR_PATH_NOT_FOUND)
        return entries;
    if (rc != ERROR_SUCCESS)
        throw wstring(ui18::CouldNotReadDislikeDurations());
    for (DWORD i = 0;; ++i) {
        wchar_t id[128]{}, data[2048]{};
        DWORD n = 128, bytes = sizeof(data), type = 0;
        rc = RegEnumValueW(key, i, id, &n, nullptr, &type, reinterpret_cast<BYTE*>(data), &bytes);
        if (rc == ERROR_NO_MORE_ITEMS)
            break;
        if (rc != ERROR_SUCCESS) {
            RegCloseKey(key);
            throw wstring(ui18::ErrorReadingTimers());
        }
        if (type != REG_SZ || !digits(id))
            continue;
        data[2047] = 0;
        if (auto e = decode(data))
            entries.emplace(id, *e);
    }
    RegCloseKey(key);
    return entries;
}
}
