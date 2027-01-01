#pragma once
#include <windows.h>
#include <string>
#include "safety.h"

namespace mb {
inline bool localFile(const std::wstring& path) {
    if (!diskPath(path))
        return false;
    wchar_t root[] = {path[0], L':', L'\\', 0};
    if (GetDriveTypeW(root) != DRIVE_FIXED)
        return false;
    // Reject traversal, ambiguous components and filesystem redirects before shell access.
    size_t pos = 3;
    while (pos < path.size()) {
        auto end = path.find(L'\\', pos);
        auto part = path.substr(pos, end - pos);
        if (part.empty() || part.back() == L'.' || part.back() == L' ')
            return false;
        auto attrs = GetFileAttributesW(path.substr(0, end).c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
            return false;
        if (end == path.npos)
            return !(attrs & FILE_ATTRIBUTE_DIRECTORY);
        if (!(attrs & FILE_ATTRIBUTE_DIRECTORY))
            return false;
        pos = end + 1;
    }
    return false;
}
}
