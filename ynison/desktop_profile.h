#pragma once
#include "start_policy.h"
#include <stdexcept>
#include <winrt/Windows.Security.Cryptography.h>

namespace ynison::startup {
using namespace winrt::Windows::Data::Json;
using std::wstring;
using Buffer = winrt::Windows::Security::Cryptography::CryptographicBuffer;
using Encoding = winrt::Windows::Security::Cryptography::BinaryStringEncoding;

inline wstring text(const JsonObject& o, const wchar_t* name) {
    return mb::str(o.GetNamedString(name, L""));
}

inline void set(const JsonObject& o, const wchar_t* name, const wstring& s) {
    o.SetNamedValue(name, JsonValue::CreateStringValue(s));
}

// Require both known settings and validate their shape before changing either.
struct Profile {
    JsonObject activity{nullptr}, timer{nullptr};
    unsigned visited = 0;

    void scan(IJsonValue const& item, unsigned depth = 0) {
        if (depth > 32 || ++visited > 100000)
            throw std::runtime_error("profile");
        if (item.ValueType() == JsonValueType::Array) {
            for (auto v : item.GetArray())
                scan(v, depth + 1);
        } else if (item.ValueType() == JsonValueType::Object) {
            for (auto pair : item.GetObject()) {
                auto k = pair.Key();
                if (k == L"WebNextYnisonActivityInterception") {
                    if (activity)
                        throw std::runtime_error("duplicate");
                    activity = pair.Value().GetObject();
                } else if (k == L"WebNextYnisonInactiveTimerDesktop") {
                    if (timer)
                        throw std::runtime_error("duplicate");
                    timer = pair.Value().GetObject();
                } else
                    scan(pair.Value(), depth + 1);
            }
        }
    }

    bool apply(const IJsonValue& root) {
        scan(root);
        if (!activity || !timer)
            return false;
        if (!knownGroup(text(activity, L"group")) || !knownGroup(text(timer, L"group")))
            return false;
        auto value = timer.GetNamedObject(L"value", JsonObject{nullptr});
        if (!value || !knownGroup(text(value, L"title")))
            return false;
        JsonObject on;
        if (activity.HasKey(L"value")) {
            auto existing = activity.GetNamedValue(L"value");
            if (existing.ValueType() == JsonValueType::Object) {
                on = existing.GetObject();
                if (on.HasKey(L"title") && !knownGroup(text(on, L"title")))
                    return false;
            } else if (existing.ValueType() != JsonValueType::Null)
                return false;
        }
        set(on, L"title", L"on");
        set(activity, L"group", L"on");
        activity.SetNamedValue(L"value", on);
        set(timer, L"group", L"off");
        set(value, L"title", L"off");
        return true;
    }
};

inline wstring transform(const JsonObject& body) {
    auto src = body.GetNamedString(L"body");
    if (src.empty() || src.size() > 4 * 1024 * 1024)
        return {};
    if (body.GetNamedBoolean(L"base64Encoded", false))
        src = Buffer::ConvertBinaryToString(Encoding::Utf8, Buffer::DecodeFromBase64String(src));
    auto root = JsonValue::Parse(src);
    if (!Profile{}.apply(root))
        return {};
    return mb::str(
        Buffer::EncodeToBase64String(Buffer::ConvertStringToBinary(root.Stringify(), Encoding::Utf8)));
}
}
