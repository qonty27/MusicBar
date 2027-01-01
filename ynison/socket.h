#pragma once
#include <objbase.h>
#include <winhttp.h>
#include "read_watch.h"
#include <random>
#include <functional>
#include "model.h"

namespace ynison::native {
using namespace winrt::Windows::Data::Json;
using std::wstring;

inline void check(bool ok) {
    if (!ok || mb::stopping)
        throw wstring(ui18::RemoteFailed());
}

inline wstring uuid() {
    GUID guid{};
    wchar_t buf[39]{};
    check(SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid, buf, 39) == 39);
    return wstring(buf + 1, 36);
}

struct Handle {
    HINTERNET h;

    explicit Handle(HINTERNET raw) : h(raw) {
        if (!raw)
            throw wstring(ui18::RemoteUnavailable());
    }

    ~Handle() {
        WinHttpCloseHandle(h);
    }

    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

struct Socket {
    Handle connection, request, socket;
    ReadWatch watch{[this](std::uint64_t until) {
        if (!mb::stopping && GetTickCount64() < until)
            return false;
        WinHttpWebSocketShutdown(socket.h, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
        return true;
    }};

    HINTERNET upgrade(const mb::Secret& secret, const wstring& metadata) {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        check(WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy)) != 0);
        check(!wcspbrk(secret.value, L"\r\n"));
        wstring headers = L"Authorization: OAuth ";
        const wstring suffix =
            L"\r\nOrigin: https://music.yandex.ru\r\nSec-WebSocket-Protocol: Bearer, v2, " +
            mb::escape(metadata) + L"\r\n";
        headers.reserve(headers.size() + wcslen(secret.value) + suffix.size());
        headers.append(secret.value).append(suffix);
        auto ok = WinHttpAddRequestHeaders(request.h, headers.c_str(), DWORD(-1), WINHTTP_ADDREQ_FLAG_ADD);
        SecureZeroMemory(headers.data(), headers.size() * sizeof(wchar_t));
        check(ok && WinHttpSetOption(request.h, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) &&
              WinHttpSendRequest(request.h, nullptr, 0, nullptr, 0, 0, 0) &&
              WinHttpReceiveResponse(request.h, nullptr));
        DWORD status = 0, size = sizeof(status);
        check(WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                  &status, &size, nullptr) &&
              status == 101);
        return WinHttpWebSocketCompleteUpgrade(request.h, 0);
    }

    Socket(HINTERNET session, const mb::Secret& secret, const wstring& host, const wchar_t* path,
           const wstring& meta)
        : connection(WinHttpConnect(session, host.c_str(), 443, 0)),
          request(
              WinHttpOpenRequest(connection.h, L"GET", path, nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE)),
          socket(upgrade(secret, meta)) {}

    void send(const wstring& json) {
        auto bytes = winrt::to_string(json);
        check(bytes.size() <= 4 * 1024 * 1024);
        check(!WinHttpWebSocketSend(socket.h, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, bytes.data(),
                                    DWORD(bytes.size())));
    }

    JsonObject read(ULONGLONG until) {
        ReadWatch::Scope deadline(watch, until);
        std::string bytes;
        for (unsigned i = 0; i < 1024; ++i) {
            char data[16384];
            DWORD n = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type{};
            if (GetTickCount64() >= until)
                throw wstring(ui18::YnisonWaitExpired());
            auto err = WinHttpWebSocketReceive(socket.h, data, sizeof(data), &n, &type);
            if (GetTickCount64() >= until)
                throw wstring(ui18::YnisonWaitExpired());
            if (err)
                throw wstring(ui18::RemoteUnavailable());
            if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
                throw wstring(ui18::YnisonTransportClosed());
            check(bytes.size() + n <= 4 * 1024 * 1024 && GetTickCount64() < until);
            bytes.append(data, n);
            if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
                return JsonObject::Parse(winrt::to_hstring(bytes));
            check(type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE);
        }
        throw wstring(ui18::RemoteFailed());
    }
};

inline wstring remoteId() {
    wchar_t saved[33]{};
    DWORD bytesRead = sizeof(saved);
    std::wstring device;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\MusicBar", L"YnisonRemoteId", RRF_RT_REG_SZ, nullptr,
                     saved, &bytesRead) == ERROR_SUCCESS)
        device = saved;
    if (device.size() != 32 || device.find_first_not_of(L"0123456789abcdef") != std::wstring::npos) {
        device.clear();
        GUID guid{};
        if (FAILED(CoCreateGuid(&guid)))
            throw wstring(ui18::RemoteFailed());
        const auto* bytes = reinterpret_cast<const unsigned char*>(&guid);
        constexpr wchar_t hex[] = L"0123456789abcdef";
        for (size_t i = 0; i < sizeof(guid); ++i) {
            device += hex[bytes[i] >> 4];
            device += hex[bytes[i] & 15];
        }
        if (RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\MusicBar", L"YnisonRemoteId", REG_SZ,
                            device.c_str(), DWORD((device.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS)
            throw wstring(ui18::RemoteFailed());
    }
    return device;
}

inline wstring registrationFor(const wstring& device) {
    // Same v1 remote-only profile as the lab SDK. No device activation or transfer.
    check(device.size() == 12 && device.find_first_not_of(L"0123456789abcdef") == wstring::npos);
    return LR"({"updateFullState":{"playerState":{"playerQueue":{"currentPlayableIndex":-1,)"
           LR"("entityType":"VARIOUS","options":{"repeatMode":"NONE"},"fromOptional":"",)"
           LR"("version":{"deviceId":")" +
           device +
           LR"("}},"status":{"paused":true,"playbackSpeed":1,)"
           LR"("version":{"deviceId":")" +
           device +
           LR"("}}},"device":{"capabilities":{"canBeRemoteController":true,)"
           LR"("canBePlayer":false},"info":{"deviceId":")" +
           device +
           LR"(","type":"WEB",)"
           LR"("title":"MusicBar Remote","appName":"MusicBar"},"volumeInfo":{}},)"
           LR"("isCurrentlyActive":false},"rid":")" +
           uuid() + LR"(","activityInterceptionType":"DO_NOT_INTERCEPT_BY_DEFAULT"})";
}

inline wstring key(const JsonObject& o, wstring name) {
    if (o.HasKey(name))
        return name;
    for (size_t p = 0; (p = name.find(L'_', p)) != wstring::npos;) {
        name.erase(p, 1);
        if (p == name.size())
            break;
        name[p] = towupper(name[p]);
        ++p;
    }
    return name;
}

inline wstring value(const JsonObject& o, const wstring& name) {
    auto k = key(o, name);
    if (!o.HasKey(k))
        return {};
    return mb::field(o, k.c_str());
}

inline JsonObject object(const JsonObject& o, const wstring& name) {
    return o.GetNamedObject(key(o, name));
}

inline void put(const JsonObject& o, const wchar_t* name, const wstring& s) {
    o.SetNamedValue(name, JsonValue::CreateStringValue(s));
}

struct InitialReport {
    unsigned frames = 0, devices = 0, desktops = 0, online = 0;
    bool listed = false, own = false;

    wstring message() const {
        if (!frames || !listed)
            return ui18::RemoteUnavailable();
        return online ? ui18::RemoteInactive() : ui18::DesktopOffline();
    }
};

struct Inactive {
    InitialReport report;
};

inline std::vector<wstring> upcoming(const JsonObject& q, unsigned index) {
    std::vector<wstring> names;
    if (q.HasKey(key(q, L"shuffle_optional")))
        throw wstring(ui18::QueueUnknown());
    auto list = q.GetNamedArray(key(q, L"playable_list"));
    // Only show entries already present in the player's ordered list.
    auto entity = value(q, L"entity_type");
    const unsigned limit = (entity == L"RADIO" || entity == L"4") ? 1u : 5u;
    for (unsigned i = index + 1; i < list.Size() && names.size() < limit; ++i) {
        auto item = list.GetObjectAt(i);
        auto type = value(item, L"playable_type"), title = value(item, L"title");
        if ((type != L"TRACK" && type != L"1") || title.empty() || title.size() > 512)
            break;
        names.push_back(title);
    }
    return names;
}

inline std::optional<Snapshot> decode(JsonObject root, InitialReport* report = nullptr,
                                      const wstring& self = {}, JsonObject* queueOut = nullptr) {
    if (root.HasKey(L"error"))
        throw wstring(ui18::YnisonServerError());
    if (root.HasKey(key(root, L"update_full_state")))
        root = object(root, L"update_full_state");
    if (report)
        ++report->frames;
    if (!root.HasKey(L"devices"))
        return {};
    auto devices = root.GetNamedArray(L"devices");
    if (report) {
        report->listed = true;
        report->devices = devices.Size();
        report->desktops = report->online = 0;
        report->own = false;
        for (auto item : devices) {
            auto d = item.GetObject();
            if (!d.HasKey(L"info"))
                continue;
            auto info = object(d, L"info");
            if (!self.empty() && value(info, L"device_id") == self)
                report->own = true;
            auto type = value(info, L"type");
            if (type == L"WEB_DESKTOP" || type == L"9") {
                ++report->desktops;
                if (!d.GetNamedBoolean(key(d, L"is_offline"), false))
                    ++report->online;
            }
        }
    }
    auto active = value(root, L"active_device_id_optional");
    if (active.empty())
        return {};
    unsigned count = 0;
    bool found = false;
    for (auto v : devices) {
        auto d = v.GetObject(), info = object(d, L"info");
        if (d.GetNamedBoolean(key(d, L"is_offline"), false))
            continue;
        auto type = value(info, L"type");
        if (type != L"WEB_DESKTOP" && type != L"9")
            continue;
        auto caps = object(d, L"capabilities");
        if (!caps.GetNamedBoolean(key(caps, L"can_be_player"), false))
            continue;
        ++count;
        if (value(info, L"device_id") != active)
            continue;
        if (value(info, L"app_name") != L"Desktop")
            throw wstring(ui18::RemoteUnsupported());
        found = true;
    }
    if (!found || count != 1)
        throw wstring(ui18::RemoteOther());
    if (!root.HasKey(key(root, L"player_state")))
        return {};
    auto p = object(root, L"player_state");
    if (!p.HasKey(key(p, L"player_queue")) || !p.HasKey(L"status"))
        return {};
    auto q = object(p, L"player_queue");
    if (!q.HasKey(key(q, L"playable_list")))
        return {};
    auto tracks = q.GetNamedArray(key(q, L"playable_list"));
    if (!tracks.Size())
        return {};
    double i = q.GetNamedNumber(key(q, L"current_playable_index"), 0);
    check(i >= 0 && i < tracks.Size() && unsigned(i) == i);
    auto t = tracks.GetObjectAt(unsigned(i));
    auto kind = value(t, L"playable_type");
    check(kind == L"TRACK" || kind == L"1");
    Snapshot s{active,
               value(t, L"playable_id"),
               value(t, L"album_id_optional"),
               value(t, L"title"),
               value(q, L"entity_id"),
               value(q, L"entity_type"),
               value(object(q, L"version"), L"version"),
               object(p, L"status").GetNamedBoolean(L"paused", false),
               unsigned(i)};
    check(mb::digits(s.id) && s.id.size() <= 24 && s.album.size() <= 24 &&
          (s.album.empty() || mb::digits(s.album)) && !s.title.empty() && s.title.size() <= 512 &&
          mb::digits(s.version));
    if (queueOut)
        *queueOut = q;
    return s;
}

inline bool idleDesktopFrame(const JsonObject& full) {
    if (!full.HasKey(L"devices") || !full.HasKey(key(full, L"player_state")) ||
        !value(full, L"active_device_id_optional").empty())
        return false;
    auto state = object(full, L"player_state");
    return state.HasKey(key(state, L"player_queue")) && state.HasKey(L"status");
}

struct Session {
    Handle http;
    wstring id;
    std::unique_ptr<Socket> state;

    explicit Session(const mb::Secret& secret)
        : http(WinHttpOpen(L"MusicBar/1.0.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0)),
          id(remoteId().substr(0, 12)) {
        check(WinHttpSetTimeouts(http.h, 4000, 4000, 6000, 12000) != 0);
        JsonObject meta;
        put(meta, L"Ynison-Device-Id", id);
        put(meta, L"Ynison-Device-Info", LR"({"app_name":"MusicBar Remote","type":"1"})");
        JsonObject response{nullptr};
        {
            Socket redirect(http.h, secret, L"ynison.music.yandex.ru",
                            L"/redirector.YnisonRedirectService/GetRedirectToYnison",
                            mb::str(meta.Stringify()));
            response = redirect.read(GetTickCount64() + 6000);
        }
        wstring host = mb::str(response.GetNamedString(L"host"));
        check(host.size() < 251 && host.ends_with(L".music.yandex.ru") &&
              host.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-") ==
                  wstring::npos);
        auto ticket = mb::str(response.GetNamedString(key(response, L"redirect_ticket")));
        check(!ticket.empty() && ticket.size() < 8192);
        put(meta, L"Ynison-Redirect-Ticket", ticket);
        auto session = value(response, L"session_id");
        if (!session.empty())
            put(meta, L"Ynison-Session-Id", session);
        state =
            std::make_unique<Socket>(http.h, secret, host, L"/ynison_state.YnisonStateService/PutYnisonState",
                                     mb::str(meta.Stringify()));
        state->send(registrationFor(id));
    }

    // A full state can omit the active ID. Never infer "idle" from an acknowledgement.
    using IdleCallback = std::function<void()>;

    Snapshot initial(JsonObject* queueOut = nullptr, IdleCallback idle = {}) {
        InitialReport report;
        auto end = GetTickCount64() + 10000;
        for (unsigned n = 0; n < 32 && GetTickCount64() < end; ++n) {
            JsonObject frame{nullptr};
            try {
                frame = state->read(end);
            } catch (...) {
                if (GetTickCount64() < end)
                    throw;
                break;
            }
            if (auto s = decode(frame, &report, id, queueOut))
                return *s;
            if (idle && report.own && report.online <= 1) {
                auto full = frame;
                if (frame.HasKey(key(frame, L"update_full_state")))
                    full = object(frame, L"update_full_state");
                if (idleDesktopFrame(full)) {
                    idle();
                    idle = {};
                }
            }
        }
        throw Inactive{report};
    }
};
}
