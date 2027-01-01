// Keep assertions active in Release test builds.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <windows.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <memory>
#include <thread>
#include <cassert>
#include "../hub/i18n.h"
#include "../services/yandex/api.h"
#include "queue.h"
#include "desktop_profile.h"

namespace test {
using namespace ynison::native;

struct Fake {
    wstring uid = L"42";

    JsonObject request(const wstring& path) {
        assert(path == L"/users/42/playlists/8");
        return JsonObject::Parse(LR"({"kind":8,"owner":{"uid":42},"tracks":[
   {"track":{"id":"99","title":"A","durationMs":12000,"albums":[{"id":7}]}}]})");
    }

    JsonObject newWave(const JsonObject& body) {
        assert(body.GetNamedArray(L"seeds").Size() == 2);
        return JsonObject::Parse(LR"({"radioSessionId":"test","batchId":"b","sequence":[
   {"track":{"id":"12","title":"One","durationMs":12000}},
   {"track":{"id":"14","title":"Two","durationMs":13000}},
   {"track":{"id":"16","title":"Three","durationMs":14000}}]})");
    }
};

struct Frames {
    std::vector<JsonObject> frames;
    size_t pos = 0;

    JsonObject read(ULONGLONG) {
        if (pos == frames.size())
            throw wstring(ui18::YnisonWaitExpired());
        return frames.at(pos++);
    }
};

struct Channel {
    Frames* state;
};

void profileTest() {
    namespace start = ynison::startup;
    auto root = JsonValue::Parse(LR"({"result":[{"WebNextYnisonActivityInterception":{"group":"default"},
 "WebNextYnisonInactiveTimerDesktop":{"group":"on","value":{"title":"on","inactiveTimeoutSec":300}},
 "other":{"group":"control"}}]})");
    JsonObject body;
    start::set(body, L"body", mb::str(root.Stringify()));
    auto encoded = start::transform(body);
    assert(!encoded.empty());
    auto output =
        JsonObject::Parse(start::Buffer::ConvertBinaryToString(
                              start::Encoding::Utf8, start::Buffer::DecodeFromBase64String(encoded)))
            .GetNamedArray(L"result")
            .GetObjectAt(0);
    assert(start::text(output.GetNamedObject(L"WebNextYnisonActivityInterception"), L"group") == L"on");
    auto timer = output.GetNamedObject(L"WebNextYnisonInactiveTimerDesktop");
    assert(start::text(timer, L"group") == L"off");
    assert(timer.GetNamedObject(L"value").GetNamedNumber(L"inactiveTimeoutSec") == 300);
    assert(start::text(output.GetNamedObject(L"other"), L"group") == L"control");
    start::set(body, L"body", LR"({"WebNextYnisonActivityInterception":{"group":"default"}})");
    assert(start::transform(body).empty());
    auto changed = JsonValue::Parse(LR"({"WebNextYnisonActivityInterception":{"group":"default"},
 "WebNextYnisonInactiveTimerDesktop":{"group":"unknown","value":{"title":"on"}}})");
    auto unchanged = changed.Stringify();
    assert(!start::Profile{}.apply(changed));
    assert(changed.Stringify() == unchanged);
}

void run() {
    assert(key(JsonObject{}, L"test_field") == L"testField");
    assert(key(JsonObject{}, L"test_") == L"test");
    profileTest();
    auto reg = JsonObject::Parse(registrationFor(L"abcdef123456"));
    auto full = object(reg, L"update_full_state");
    assert(!full.GetNamedBoolean(L"isCurrentlyActive"));
    auto caps = object(object(full, L"device"), L"capabilities");
    assert(!caps.GetNamedBoolean(L"canBePlayer") && caps.GetNamedBoolean(L"canBeRemoteController"));
    InitialReport report;
    assert(!decode(JsonObject{}, &report));
    assert(report.message() == ui18::RemoteUnavailable());
    assert(report.frames == 1 && !report.listed);
    auto passive = JsonObject::Parse(
        LR"({"devices":[{"info":{"type":"WEB_DESKTOP"},"is_offline":true},{"info":{"device_id":"test"}}]})");
    assert(!decode(passive, &report, L"test"));
    assert(report.message() == ui18::DesktopOffline());
    assert(report.devices == 2 && report.desktops == 1 && !report.online && report.own);
    auto root = JsonObject::Parse(LR"({"activeDeviceIdOptional":"pc","devices":[
  {"info":{"deviceId":"pc","type":"WEB_DESKTOP","appName":"Desktop","appVersion":"5.133.2"},
  "capabilities":{"canBePlayer":true}}],"playerState":{"status":{"paused":false},
  "playerQueue":{"playableList":[{"playableId":"23","playableType":"TRACK","title":"Test"}],
  "version":{"version":"123456789012345678"}}}})");
    assert(!idleDesktopFrame(passive));
    assert(!idleDesktopFrame(root));
    auto idle = JsonObject::Parse(root.Stringify());
    idle.Remove(L"activeDeviceIdOptional");
    assert(idleDesktopFrame(idle));
    put(idle, L"activeDeviceIdOptional", L"phone");
    assert(!idleDesktopFrame(idle));
    JsonObject captured{nullptr};
    auto s = decode(root, nullptr, {}, &captured);
    assert(upcoming(captured, 0).empty());
    auto ordered = JsonObject::Parse(
        LR"({"playable_list":[{},{"playable_type":"TRACK","title":"Next"},{"playable_type":"1","title":"Last"}]})");
    assert(upcoming(ordered, 1) == std::vector<wstring>{L"Last"});
    put(ordered, L"entity_type", L"RADIO");
    assert(upcoming(ordered, 0) == std::vector<wstring>{L"Next"});
    put(ordered, L"entity_type", L"4");
    assert(upcoming(ordered, 0) == std::vector<wstring>{L"Next"});
    put(ordered, L"entity_type", L"PLAYLIST");
    assert((upcoming(ordered, 0) == std::vector<wstring>{L"Next", L"Last"}));
    ordered.SetNamedValue(L"shuffleOptional", JsonObject{});
    bool unknown = false;
    try {
        upcoming(ordered, 0);
    } catch (const wstring& why) {
        unknown = why == ui18::QueueUnknown();
    }
    assert(unknown);
    assert(s && s->id == L"23" && s->version == L"123456789012345678" && !s->paused);
    auto device = root.GetNamedArray(L"devices").GetObjectAt(0);
    auto info = object(device, L"info");
    put(info, L"appVersion", L"6.0.1");
    assert(decode(root) == s);
    info.Remove(L"appVersion");
    assert(decode(root) == s);
    put(info, L"appName", L"Browser");
    bool rejectedApp = false;
    try {
        decode(root);
    } catch (const wstring& why) {
        rejectedApp = why == ui18::RemoteUnsupported();
    }
    assert(rejectedApp);
    put(info, L"appName", L"Desktop");
    auto playerCaps = object(device, L"capabilities");
    playerCaps.SetNamedValue(L"canBePlayer", JsonValue::CreateBooleanValue(false));
    bool rejectedRemote = false;
    try {
        decode(root);
    } catch (const wstring& why) {
        rejectedRemote = why == ui18::RemoteOther();
    }
    assert(rejectedRemote);
    playerCaps.SetNamedValue(L"canBePlayer", JsonValue::CreateBooleanValue(true));
    put(root, L"activeDeviceIdOptional", L"phone");
    bool refused = false;
    try {
        decode(root);
    } catch (const wstring&) {
        refused = true;
    }
    assert(refused);
    Fake fake;
    for (auto mode : {ynison::Mode::Playlist, ynison::Mode::Discover}) {
        auto q = prepare(fake, mode, L"8", *s);
        auto wire = JsonObject::Parse(encode(q, L"remote"));
        auto state = object(object(wire, L"update_player_state"), L"player_state");
        auto queue = object(state, L"player_queue");
        assert(value(object(queue, L"version"), L"version") ==
               value(object(object(state, L"status"), L"version"), L"version"));
        assert(!queue.HasKey(L"shuffleOptional") && !queue.HasKey(L"currentPlayableIndex"));
        assert(!object(state, L"status").HasKey(L"paused"));
        auto list = queue.GetNamedArray(L"playableList");
        auto nextTitles = upcoming(queue, 0);
        if (mode == ynison::Mode::Playlist)
            assert(nextTitles.empty());
        else
            assert(nextTitles == std::vector<wstring>{L"Two"});
        auto ack = JsonObject::Parse(LR"({"rid":"ack"})");
        auto good = JsonObject::Parse(root.Stringify());
        put(good, L"activeDeviceIdOptional", L"pc");
        good.SetNamedValue(L"playerState", state);
        Frames frames{{ack, passive, good}};
        Channel channel{&frames};
        auto result = awaitQueue(channel, *s, q);
        assert(result.id == q.first && frames.pos == 3);
        auto error = JsonObject::Parse(LR"({"error":{"code":3,"message":"private"}})");
        for (auto failure : {error, root}) {
            Frames bad{{failure, good}};
            Channel rejected{&bad};
            bool stopped = false;
            try {
                awaitQueue(rejected, *s, q);
            } catch (const wstring& why) {
                stopped = true;
                assert(why.find(L"private") == wstring::npos);
                assert(why == (failure.HasKey(L"error") ? ui18::YnisonServerError() : ui18::RemoteOther()));
            }
            assert(stopped && bad.pos == 1);
        }
        auto wave = object(object(queue, L"queue"), L"wave_queue");
        if (mode == ynison::Mode::Playlist) {
            assert(list.Size() == 1 && q.first == L"99" && q.entity == L"42:8");
            assert(value(list.GetObjectAt(0), L"album_id_optional") == L"7");
        } else {
            assert(list.Size() == 2 && q.first == L"12");
            auto next = wave.GetNamedArray(L"recommendedPlayableList");
            assert(next.Size() == 2 &&
                   value(next.GetObjectAt(0), L"playable_id") == value(list.GetObjectAt(1), L"playable_id"));
        }
    }
}
}

int main() {
    winrt::init_apartment();
    test::run();
    winrt::uninit_apartment();
}
