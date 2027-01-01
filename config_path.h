#pragma once
#include <windows.h>
#include <shlobj.h>
#include "config_policy.h"

namespace mb::config {
inline std::wstring file, exe;
inline bool portable = false;

inline bool exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

inline bool prepare(const std::wstring& path, const std::wstring& seed) {
    if (!exists(path) && exists(seed)) {
        if (CopyFileW(seed.c_str(), path.c_str(), TRUE)) {
            if (!SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL))
                return false;
        } else if (GetLastError() != ERROR_FILE_EXISTS)
            return false;
    }
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(h);
    return true;
}

inline bool init() {
    std::wstring full(32768, L'\0');
    DWORD n = GetModuleFileNameW(nullptr, full.data(), DWORD(full.size()));
    if (!n || n >= full.size())
        return false;
    exe = full.substr(0, n);
    auto pos = exe.find_last_of(L'\\');
    if (pos == exe.npos)
        return false;
    const auto dir = exe.substr(0, pos + 1);
    const auto local = dir + L"MusicBar.ini", portableSeed = dir + L"MusicBar.portable.ini";
    const bool installed = exists(dir + L"MusicBar.installed");
    // Installed copies always use the installer template. Keep legacy markers working.
    const bool bundled = !installed && exists(portableSeed);
    const bool marked = bundled || exists(dir + L"MusicBar.portable");
    const auto defaults = bundled ? portableSeed : dir + L"MusicBar.defaults.ini";
    const auto mode = choose(installed, marked, !installed && prepare(local, defaults));
    portable = marked && !installed;
    if (mode != Mode::User) {
        file = local;
        return true;
    }
    wchar_t base[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, base)))
        return false;
    const auto folder = std::wstring(base) + L"\\MusicBar";
    if (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        return false;
    file = folder + (portable ? L"\\Portable.ini" : L"\\MusicBar.ini");
    return prepare(file, exists(local) ? local : defaults);
}
}
