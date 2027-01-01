#pragma once
#include "local_file.h"
#include <wincrypt.h>
#include <wintrust.h>
#include <softpub.h>

namespace musicbar::launcher {
inline bool verifyPublisher(const std::wstring& path, HANDLE image) {
    if (!mb::localFile(path))
        return false;
    WINTRUST_FILE_INFO file{};
    file.cbStruct = sizeof(file);
    file.hFile = image;
    file.pcwszFilePath = path.c_str();
    WINTRUST_DATA data{};
    data.cbStruct = sizeof(data);
    data.dwUIChoice = WTD_UI_NONE;
    data.dwUnionChoice = WTD_CHOICE_FILE;
    data.pFile = &file;
    data.dwStateAction = WTD_STATEACTION_VERIFY;
    data.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
    GUID policy = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    LONG status = WinVerifyTrust(nullptr, &policy, &data);
    bool allowed = false;
    if (status == ERROR_SUCCESS && data.hWVTStateData) {
        auto module = GetModuleHandleW(L"wintrust.dll");
        auto getData = reinterpret_cast<decltype(&WTHelperProvDataFromStateData)>(
            GetProcAddress(module, "WTHelperProvDataFromStateData"));
        auto getSigner = reinterpret_cast<decltype(&WTHelperGetProvSignerFromChain)>(
            GetProcAddress(module, "WTHelperGetProvSignerFromChain"));
        auto provider = getData ? getData(data.hWVTStateData) : nullptr;
        auto signer = provider && getSigner ? getSigner(provider, 0, FALSE, 0) : nullptr;
        if (signer && signer->csCertChain && signer->pasCertChain && signer->pasCertChain[0].pCert) {
            wchar_t org[256]{};
            DWORD n = CertGetNameStringW(signer->pasCertChain[0].pCert, CERT_NAME_ATTR_TYPE, 0,
                                         const_cast<char*>(szOID_ORGANIZATION_NAME), org, 256);
            if (n > 1 && n < 256 && wcslen(org) == n - 1) {
                for (auto name : {L"Yandex LLC", L"LLC Yandex", L"Yandex Music LLC", L"LLC Yandex Music",
                                  L"Yandex Music", L"ООО \"Яндекс\"", L"ООО \"Яндекс Музыка\""})
                    if (!_wcsicmp(org, name)) {
                        allowed = true;
                        break;
                    }
            }
        }
    }
    data.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(nullptr, &policy, &data);
    return allowed;
}

// Deny writes and deletion from signature verification through process creation.
class PlayerLock {
    HANDLE image = INVALID_HANDLE_VALUE;

  public:
    explicit PlayerLock(const std::wstring& path) {
        if (!mb::localFile(path))
            return;
        image = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                            FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (image == INVALID_HANDLE_VALUE)
            return;
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(image, &info) ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
            !verifyPublisher(path, image)) {
            CloseHandle(image);
            image = INVALID_HANDLE_VALUE;
        }
    }

    PlayerLock(const PlayerLock&) = delete;
    PlayerLock& operator=(const PlayerLock&) = delete;

    ~PlayerLock() {
        if (image != INVALID_HANDLE_VALUE)
            CloseHandle(image);
    }

    explicit operator bool() const {
        return image != INVALID_HANDLE_VALUE;
    }
};

inline bool trustedPlayer(const std::wstring& path) {
    return bool(PlayerLock(path));
}
}
