// Keep assertions active in Release test builds.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "hub/i18n.h"
#include "ynison/model.h"
#include "ynison/start_policy.h"
#include "ynison/recovery_policy.h"
#include "player_model.h"
#include "services/service.h"
#include "hub/text_mask.h"
#include "idle.h"
#include "appearance.h"
#include "browser_audio.h"
#include "timed.h"
#include "hub/app_volume_model.h"
#include "core.h"
#include "oauth.h"
#include "controls_model.h"
#include "safety.h"
#include "config_policy.h"
#include "hub/text_limits.h"
#include <cassert>
#include "hub/cover_art.h"
#include "ynison/read_watch.h"
#include <future>
using namespace mb;

int main() {
    for (bool installed : {false, true})
        for (bool portable : {false, true})
            for (bool writable : {false, true}) {
                auto mode = config::choose(installed, portable, writable);
                assert((mode == config::Mode::User) == (installed || !writable));
                assert((mode == config::Mode::Portable) == (!installed && portable && writable));
            }
    assert(config::command(L"C:\\My Apps\\MusicBar.exe") == L"\"C:\\My Apps\\MusicBar.exe\"");
    {
        media_session::CoverArt art(std::vector<uint32_t>(192 * 192, 42));
        const auto copy = art;
        assert(copy.pixels().data() == art.pixels().data());
        assert(copy == media_session::CoverArt(std::vector<uint32_t>(192 * 192, 42)));
        art = media_session::CoverArt{};
        assert(art.empty() && copy.pixels().back() == 42 && copy != art);
    }
    {
        std::promise<std::thread::id> first, second;
        auto a = first.get_future(), b = second.get_future();
        ynison::ReadWatch watch([&](std::uint64_t deadline) {
            if (deadline == 0)
                return false;
            (deadline == 1 ? first : second).set_value(std::this_thread::get_id());
            return true;
        });
        for (int n = 0; n < 1000; ++n) {
            ynison::ReadWatch::Scope scope(watch, 0);
        }
        {
            ynison::ReadWatch::Scope scope(watch, 1);
            assert(a.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
        }
        {
            ynison::ReadWatch::Scope scope(watch, 2);
            assert(b.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
        }
        assert(a.get() == b.get());
    }
    {
        using namespace appearance;
        static_assert(percent(L"", 55) == 55 && percent(L"bad", 55) == 55);
        static_assert(percent(L"75%", 55) == 55 && percent(L"-1", 55) == 55);
        static_assert(percent(L"0", 55) == 0 && percent(L"100", 55) == 100);
        static_assert(percent(L"98", 0, maxTransparency) == 80);
        static_assert(alpha(0) == 255 && alpha(50) == 128 && alpha(100) == 51);
        std::uint32_t layers[] = {0u, 0xff804020u, 0x80402010u, 0xffffffffu};
        fadeBackground(layers, 3, 0);
        assert(layers[1] == 0xff804020u && layers[2] == 0x80402010u);
        fadeBackground(layers, 3, 50);
        assert(layers[0] == 0 && layers[1] == 0x80402010u && layers[2] == 0x40201008u);
        assert(layers[3] == 0xffffffffu);
        for (int n = 0; n <= maxTransparency; ++n) {
            std::uint32_t white = 0xffffffffu;
            fadeBackground(&white, 1, n);
            assert(white == 0x01010101u * alpha(n));
        }
        static_assert(position(-10, 200, 100) == 0 && position(210, 200, 80) == 80);
        static_assert(position(50, 200, 80) == 20 && position(100, 0, 100) == 0);
        for (int n = 0; n <= 100; ++n)
            assert(percent(std::to_wstring(n), 55) == n);
    }
    {
        using namespace ynison::recovery;
        DesktopCycle cycle;
        assert(!cycle.preparePlay(0));
        for (Tick now : {1000ULL, 20000ULL}) {
            cycle.reset(now);
            assert(cycle.preparePlay(now + 100) && !cycle.preparePlay(now + 300000));
            cycle.playSent();
            assert(!cycle.preparePlay(now + 500));
            assert(cycle.allowed(now, false));
            cycle.claim(now);
            assert(!cycle.allowed(now + 5000, false));
            assert(cycle.allowed(now + 5000, true));
            assert(cycle.allowed(now + 300000, false));
        }
        Wake startup;
        startup.linked(100, false);
        assert(startup.waitingForPlayback && !startup.active(400000));
        startup.playback(400000);
        assert(!startup.waitingForPlayback && startup.active(400000));
        startup.playback(500000);
        assert(!startup.active(700000));
        startup.linked(800000, true);
        assert(!startup.waitingForPlayback && startup.active(800000));
        startup.playback(1000000);
        assert(!startup.active(1100000));
        Wake wake;
        assert(!wake.active(0) && !wake.scan(0));
        wake.begin(100);
        assert(!wake.scan(3099) && wake.scan(3100));
        assert(!wake.scan(8099) && wake.scan(8100));
        assert(!wake.active(300100) && !wake.scan(300100));
        Plan p;
        p.start(100);
        assert(!p.ready(3099) && p.ready(3100));
        auto stale = p.generation;
        p.start(500);
        assert(!p.finish(4000, stale, Result::Verified) && p.due == 3500);
        assert(!p.finish(3500, p.generation, Result::Verified) && p.confirming);
        assert(!p.ready(28499) && p.ready(28500));
        assert(p.finish(28500, p.generation, Result::Verified) && !p.expires);
        p.start(0);
        for (unsigned n = 0; n < 4; ++n) {
            auto t = p.due;
            assert(!p.finish(t, p.generation, Result::Retry));
            assert(p.due == t + (5000u << n));
        }
        assert(!p.finish(p.due, p.generation, Result::Retry) && !p.expires);
        p.start(0);
        assert(!p.finish(3000, p.generation, Result::Stop) && !p.expires);
        p.start(0);
        assert(p.expired(300000) && !p.ready(300000));
        assert(!p.finish(300000, p.generation, Result::Verified));
        p.start(0);
        assert(!p.finish(3000, p.generation, Result::Verified));
        assert(!p.finish(28000, p.generation, Result::Retry) && !p.confirming);
        p.cancel();
        assert(!p.ready(99999));
    }
    {
        using namespace ynison::startup;
        for (unsigned i = 0; i < 16; ++i) {
            const bool running = i & 1, nativeMode = i & 2, linked = i & 4, consent = i & 8;
            auto r = route(running, nativeMode, linked, consent);
            assert((r == Route::Linked) == (i == 14));
            assert((r == Route::Existing) == running);
        }
        assert(needsSyncOffer(true, true, L""));
        assert(!needsSyncOffer(true, true, L"0") && !needsSyncOffer(true, true, L"1"));
        assert(!needsSyncOffer(false, true, L"") && !needsSyncOffer(true, false, L""));
        assert(knownGroup(L"default") && knownGroup(L"off") && knownGroup(L"on"));
        assert(!knownGroup(L"") && !knownGroup(L"unknown"));
        assert(page(L"page", L"music-application://desktop/index"));
        assert(!page(L"worker", L"about:blank"));
        assert(!page(L"page", L"https://music.yandex.ru/"));
        assert(endpoint(L"https://api.music.yandex.net/account/experiments/details?lang=ru"));
        assert(!endpoint(L"https://api.music.yandex.net/account/experiments/details/other"));
        assert(!endpoint(L"https://api.music.yandex.net/account/status"));
    }
    {
        using ynison::Mode;
        assert(ynison::seeds(Mode::Normal, L"7").at(0) == L"user:onyourwave");
        assert(ynison::seeds(Mode::Discover, L"7").at(1) == L"settingDiversity:discover");
        assert(ynison::seeds(Mode::ByTrack, L"7").at(0) == L"track:7");
        assert(ynison::seeds(Mode::ByTrack, L"7:3").empty());
        ynison::Snapshot before{L"pc", L"1", L"2", L"A", L"old", L"RADIO", L"10"};
        ynison::Snapshot now{L"pc", L"7", L"3", L"B", L"123:8", L"PLAYLIST", L"11"};
        auto ok = [&] { return ynison::confirmed(before, now, L"7", L"123:8", true); };
        assert(ok());
        now.type = L"2";
        assert(ok());
        now.type = L"PLAYLIST";
        assert(ynison::differences(before, now, L"8", L"123:8", true) == L" track");
        assert(ynison::differences(before, now, L"7", L"123:9", true) == L" entityId");
        now.paused = true;
        assert(!ok());
        now.paused = false;
        now.index = 1;
        assert(!ok());
        now.index = 0;
        now.device = L"other";
        assert(!ok());
        now.device = L"pc";
        now.version = L"10";
        assert(!ok());
        now.version = L"11";
        now.type = L"RADIO";
        assert(!ok());
        now.entity = L"track:1";
        assert(ynison::confirmed(before, now, L"7", L"track:1", false));
        assert(!ynison::confirmed(before, now, L"8", L"track:1", false));
    }
    {
        ynison::Local a{L"YandexMusic.exe", {L"One", L"A", L"Album"}, true};
        auto b = a;
        assert(ynison::unchanged(a, a, L"one", false));
        assert(!ynison::unchanged(a, a, L"One", true));
        assert(!ynison::observed(a, a, L"One"));
        b.song.title = L"Two";
        assert(!ynison::unchanged(b, a, L"One", false));
        assert(ynison::observed(b, a, L"Two"));
        assert(!ynison::observed(b, a, L"Three"));
        b.playing = false;
        assert(!ynison::observed(b, a, L"Two"));
        b.playing = true;
        b.source = L"Spotify.exe";
        assert(!ynison::observed(b, a, L"Two"));
        assert(!ynison::unchanged(b, b, L"Two", false));
    }
    {
        using View = std::wstring_view;
        ui18::select(L"en");
        assert(View(ui18::Settings()) == L"Settings");
        assert(ui18::format(ui18::AppVolumePercent(), {{L"app", L"A{percent}"}, {L"percent", L"42"}}) ==
               L"A{percent} volume: 42%");
        ui18::select(L"ru");
        assert(View(ui18::Settings()) == L"Настройки");
        assert(ui18::format(ui18::MonitorOnly(), {{L"monitor", L"2"}}) == L"Только монитор 2");
        for (auto code : {L"", L"system", L"unknown"}) {
            ui18::select(code, true);
            assert(!ui18::english());
            ui18::select(code, false);
            assert(ui18::english());
        }
        ui18::select(L"en", true);
        assert(ui18::english());
        ui18::select(L"ru", false);
        assert(!ui18::english());
        auto fields = [](View text) {
            std::vector<View> names;
            for (auto pos = text.find(L'{'); pos != View::npos; pos = text.find(L'{')) {
                auto end = text.find(L'}', pos);
                assert(end != View::npos && end > pos + 1);
                names.push_back(text.substr(pos, end - pos + 1));
                text.remove_prefix(end + 1);
            }
            std::sort(names.begin(), names.end());
            return names;
        };
        auto checkLabel = [&](ui18::Label label, View ru, View en) {
            assert(!ru.empty() && !en.empty() && fields(ru) == fields(en));
            for (auto ch : en)
                assert(ch < 0x0400 || ch > 0x04ff);
            ui18::select(L"en");
            assert(label() == en);
            ui18::select(L"ru");
            assert(label() == ru);
        };
#define MB_TEXT(key, ru, en) checkLabel(ui18::key, ru, en);
#include "hub/translations.inc"
#undef MB_TEXT
    }
    {
        using namespace services;
        assert(yandex::normalized(L"  ЁЖ  И DJ ") == L"ёж и dj");
        assert(yandex::normalized(L"Track (Remix)") != yandex::normalized(L"Track"));
        const std::wstring ym = L"YandexMusic.exe", other = L"Spotify.exe";
        assert(!capabilities(false, ym).buttons());
        assert(capabilities(true, ym).buttons() == 56);
        assert(capabilities(true, L"ru.yandex.desktop.music").waves);
        assert(!capabilities(true, other).buttons());
        assert(!capabilities(true, L"Chrome.YandexMusic").buttons());
        assert(!capabilities(true, L"fake-yandex-music.exe").buttons());
        mb::Song track{L"Title", L"Artist", L"Album"};
        assert(librarySong(true, ym, track).title == track.title);
        assert(librarySong(true, other, track).title.empty());
        assert(librarySong(false, ym, track).title.empty());
        assert(browser(L"chrome.exe") && browser(L"MSEdge") && browser(L"308046B0AF4A39CB"));
        assert(browser(L"ru.yandex.browser") && browser(L"Browser.exe") &&
               browser(L"opaque", L"Яндекс Браузер"));
        assert(browser(L"opaque", L"Яндекс.Браузер") && !browser(L"Яндекс Музыка"));
        assert(!browser(ym) && !browser(other));
        assert(!playerSource(L"Chrome") && !playerSource(L"ru.yandex.browser.default"));
        assert(!playerSource(L"opaque", L"Яндекс Браузер") && !playerSource(L""));
        assert(playerSource(ym, L"Яндекс Музыка") && playerSource(other));
        assert(priority(other, ym, true, true) < 0);
        assert(priority(ym, ym, false, false) >= 0);
        assert(priority(ym, L"", true, false) > priority(other, L"", false, true));
    }
    {
        // Padding must not bleed into the next row of a glyph.
        constexpr uint32_t white = 0xffffff;
        const uint32_t mask[] = {0, 0, 0, 0, white, white, white, white, white, 0};
        assert((kui::coverage<4, 2>(mask, 5) == 128));
        assert((kui::coverage<2, 2>(mask + 2, 5) == 128));
        assert((kui::coverage<2, 1>(mask, 5) == 0));
        assert((kui::coverage<2, 1>(mask + 5, 5) == 255));
        assert((kui::coverage<1, 1>(mask + 4, 5) == 255));
    }
    {
        player::TrackGap gap;
        assert(!gap.defer(false, false, 1));
        assert(gap.defer(true, false, 100) && gap.defer(true, false, 700));
        assert(!gap.defer(true, false, 750));
        assert(!gap.defer(true, true, 751) && gap.until == 0);
        assert(gap.defer(true, false, 800) && !gap.defer(true, true, 820) && gap.until == 0);
        player::SeekHold seek;
        seek.begin(100);
        assert(seek.hold(200, 900000000, 100000000, true));
        assert(seek.hold(400, 900000000, 0, false));
        assert(!seek.hold(500, 900000000, 901000000, true));
        assert(!seek.hold(510, 900000000, 100000000, true));
        seek.begin(600);
        seek.begin(1800);
        assert(seek.hold(2500, 0, 800000000, true));
        assert(!seek.hold(3600, 0, 800000000, true));
        player::Hover h;
        assert(h.step(true, 40, true) && h.opacity() > 0 && h.opacity() < 1);
        float partial = h.opacity();
        assert(h.step(false, 20, true) && h.opacity() < partial);
        assert(!h.step(true, 200, true) && h.opacity() == 1);
        assert(!h.step(false, 0, false) && h.opacity() == 0);
    }
    {
        assert(diskPath(L"C:\\Programs\\Music.exe"));
        for (auto invalid : {L"", L"X:music.exe", L"\\\\host\\share\\app.exe", L"\\\\?\\C:\\app.exe",
                             L"C:\\file:stream", L"1:\\bad", L"https://site"})
            assert(!diskPath(invalid));
        assert(fits(7, 1, 8) && !fits(8, 1, 8) && !fits(1, size_t(-1), 8));
        const std::wstring pair{wchar_t(0xd83c), wchar_t(0xdfb5)};
        const auto title = L"A" + pair + L" BC";
        assert(utf16::next(title, 1) == 3);
        assert(utf16::capped(title, 2) == L"A");
        assert(utf16::capped(title, 3) == L"A" + pair);
        assert(utf16::capped(std::wstring(1023, L'a') + pair, 1024).size() == 1023);
        for (size_t width = 0; width <= title.size(); ++width) {
            auto out = utf16::ellipsis(title, [&](const auto& t) { return t.size() <= width; });
            assert(out.back() == 0x2026 && (out.size() <= width || out.size() == 1));
            assert(!utf16::splits(title, out.size() - 1));
        }
        Inbox<int> queue;
        assert(!queue.take());
        assert(!queue.post(std::make_unique<int>(1), [] { return false; }));
        assert(!queue.take());
        for (int n : {2, 3})
            assert(queue.post(std::make_unique<int>(n), [] { return true; }));
        assert(*queue.take() == 2 && *queue.take() == 3 && !queue.take());
        assert(queue.postOrDefer(std::make_unique<int>(5), [] { return false; }));
        assert(queue.postOrDefer(std::make_unique<int>(6), [] { return true; }));
        assert(queue.postOrDefer(std::make_unique<int>(7), [] { return false; }));
        assert(queue.takeDeferred() == 2 && !queue.takeDeferred());
        for (int n : {5, 6, 7})
            assert(*queue.take() == n);
        assert(!queue.take());
        queue.close();
        assert(!queue.postOrDefer(std::make_unique<int>(8), [] { return false; }));
        assert(!queue.takeDeferred());
        assert(!queue.post(std::make_unique<int>(4), [] { return true; }));
    }
    {
        static_assert(sizeof(controls::LegacyOptions) == 12);
        auto migrated = controls::migrate({65, {0x0631, 0x064c, 0x0644, 0x0653}});
        assert(controls::valid(migrated) && migrated.buttons == 65 && migrated.keys[3] == 0x0653);
        assert(controls::actionAt(0) == controls::PlayPause && controls::actionAt(4) == controls::Louder);
        unsigned seen = 0;
        for (int row = 0; row < controls::actions; row++) {
            int action = controls::actionAt(row);
            assert(controls::enabled(action, true));
            assert(controls::enabled(action, false) == (row < 5));
            if (row < 5)
                assert(!migrated.keys[action]);
            seen |= 1u << action;
        }
        assert(seen == 511);
        migrated.keys[controls::Louder] = 0x0631;
        assert(!controls::valid(migrated));
        migrated.keys[controls::Louder] = 0x0626;
        assert(controls::valid(migrated));
        migrated.keys[controls::Quieter] = 0x0e26;
        assert(!controls::valid(migrated));
        auto o = controls::defaults(true, true);
        assert(controls::valid(o) && o.keys[0] == 0x0631 && o.keys[1] == 0x064c && o.keys[2] == 0x0644 &&
               !o.keys[3]);
        auto off = controls::defaults(false, false);
        for (auto k : off.keys)
            assert(k == 0);
        assert(controls::valid(off));
        o.keys[3] = 0x0e31;
        assert(!controls::valid(o));
        o.keys[3] = 0x067b;
        assert(!controls::valid(o));
        o.keys[3] = 0x0141;
        assert(!controls::valid(o));
        o.keys[3] = 0x0241;
        assert(controls::valid(o));
        o.buttons = 128;
        assert(!controls::valid(o));
        for (unsigned mask = 0; mask <= 127; ++mask)
            for (int i = 0; i < 7; ++i) {
                const bool chosen = (mask & (1u << i)) != 0;
                assert(controls::visible(mask, i, false, 0) == chosen);
                assert(controls::visible(mask, i, false, 2) == (chosen && (i < 3 || i == 6)));
                assert(controls::visible(mask, i, true, 0) == (i == 1));
            }
    }
    assert(player::clockText(1050000000) == L"1:45" && player::clockText(0) == L"0:00");
    assert(player::scroll(0, 4, 1) == 0 && player::scroll(30, 0, 1) == 0);
    assert(player::scroll(30, 1.7, 1) == 30 && player::scroll(30, 3.4, 1) == 0);
    for (int i = 0; i < 1000; i++) {
        int x = player::scroll(333, i * .04, 1.5);
        assert(x >= 0 && x <= 333);
    }
    assert(player::tint({}, false, 0xe9ad72) == 0xe9ad72);
    assert(player::tint({0xff888888}, false, 0xe9ad72) == 0xe9ad72);
    assert(player::tint({0xff00ff00}, false, 0xe9ad72) == 0x55ff55);
    assert(player::tint({}, false) == 0x79c6ff);
    assert(player::tint({0xffff0000}, false) == 0xff5555);
    assert(player::tint({0xff0000ff}, true) == 0x000089);
    using idle::Action;
    assert(idle::selectedPlayer(L"player", L"", false, false, false) == Action::Wait);
    assert(idle::selectedPlayer(L"player", L"other", false, true, false) == Action::Wait);
    assert(idle::selectedPlayer(L"player", L"player", false, false, false) == Action::Wait);
    assert(idle::selectedPlayer(L"player", L"player", false, true, false) == Action::Session);
    assert(idle::selectedPlayer(L"player", L"player", true, true, false) == Action::Finished);
    assert(idle::selectedPlayer(L"player", L"player", false, true, true) == Action::Finished);
    assert(idle::selectedPlayer(L"", L"", false, true, false) == Action::Finished);
    assert(idle::needsPlayerPlay(false, false, false, false));
    assert(!idle::needsPlayerPlay(false, true, false, false));
    assert(!idle::needsPlayerPlay(false, true, true, false));
    assert(idle::needsPlayerPlay(false, true, true, true));
    assert(!idle::needsPlayerPlay(true, false, true, true));
    assert(idle::choose(false, false, false, false, false) == Action::Wait);
    assert(idle::choose(false, false, true, false, false) == Action::Invoke);
    assert(idle::choose(false, true, true, false, false) == Action::Session);
    assert(idle::choose(false, true, true, true, false) == Action::Wait);
    assert(idle::choose(false, false, true, true, true) == Action::Open);
    assert(idle::choose(true, true, true, true, true) == Action::Finished);
    {
        using namespace std::chrono;
        auto utc = [](year_month_day date) {
            return duration_cast<seconds>(sys_days{date}.time_since_epoch()).count() + 12345;
        };
        assert(timed::deadline(utc(2024y / January / 31), -1) == utc(2024y / February / 29));
        assert(timed::deadline(utc(2025y / January / 31), -1) == utc(2025y / February / 28));
        assert(timed::deadline(utc(2025y / November / 30), -3) == utc(2026y / February / 28));
        assert(timed::deadline(utc(2025y / August / 31), -6) == utc(2026y / February / 28));
        assert(timed::deadline(100, 3650) == 100 + 3650 * 86400);
        timed::Entries entries{{L"1", {102, L"", L"A"}}, {L"2", {99, L"", L"B"}}, {L"3", {99, L"", L"C"}}};
        assert((timed::orderedIds(entries) == std::vector<wstring>{L"2", L"3", L"1"}));
        assert(timed::lastPage(0) == 0 && timed::lastPage(7) == 0 && timed::lastPage(8) == 1);
        assert(timed::lastPage(14) == 1 && timed::lastPage(15) == 2);
        timed::Entry item{1000, L"2026-01-01", L"A | Б"};
        auto saved = timed::decode(timed::encode(item));
        assert(saved && saved->title == item.title && saved->stamp == item.stamp && saved->until == 1000);
        assert(!timed::decode(L"broken") && !timed::decode(L"12345678912345678912345||t"));
        assert(timed::decide(item, 999, item.stamp) == timed::Action::Keep);
        assert(timed::decide(item, 1000, item.stamp) == timed::Action::Remove);
        assert(timed::decide(item, 2000, item.stamp) == timed::Action::Remove);
        assert(timed::decide(item, 2000, std::nullopt) == timed::Action::Forget);
        assert(timed::decide(item, 2000, L"new") == timed::Action::Forget);
    }
    using namespace browser_audio;
    assert(browser(L"chrome") && browser(L"browser") && browser(L"msedge") && !browser(L"yandexmusic"));
    assert(delaySetting(L"") == 5 && delaySetting(L"0") == 5 && delaySetting(L"7s") == 5);
    assert(delaySetting(L"60") == 60 && delaySetting(L"9999999999999") == 5);
    for (int on : delays)
        for (int off : delays) {
            Detector custom;
            for (int t = 0; t < on * 1000; t += 100)
                assert(custom.sample(t, true, on * 1000, off * 1000) == Edge::None);
            assert(custom.sample(on * 1000, true, on * 1000, off * 1000) == Edge::Pause);
            assert(custom.sample((on + off) * 1000 - 1, false, on * 1000, off * 1000) == Edge::None);
            assert(custom.sample((on + off) * 1000, false, on * 1000, off * 1000) == Edge::Resume);
        }
    Detector d;
    assert(d.sample(0, true) == Edge::None);
    assert(d.sample(300, false) == Edge::None);
    assert(d.sample(6000, false) == Edge::None);
    for (int t = 7000; t < 12000; t += 100)
        assert(d.sample(t, true) == Edge::None);
    assert(d.sample(12000, true) == Edge::Pause);
    assert(d.sample(16999, false) == Edge::None);
    assert(d.sample(17000, true) == Edge::None);
    assert(d.sample(21999, false) == Edge::None);
    assert(d.sample(22000, false) == Edge::Resume);
    assert(d.sample(23000, false) == Edge::None);
    PauseState automatic;
    automatic.observe(0, 5, true);
    assert(!automatic.confirmed());
    automatic.begin(12000);
    automatic.observe(12001, 4, true);
    assert(automatic.waiting());
    automatic.observe(12450, 5, true);
    automatic.observe(22000, 5, true);
    assert(decide(true, automatic.confirmed(), 5, true) == Request::Play);
    automatic.observe(22100, 4, true);
    automatic.observe(22200, 5, true);
    assert(!automatic.confirmed());
    for (int status : {0, 3, 5}) {
        automatic.begin(0);
        automatic.observe(100, 5, true);
        automatic.observe(200, status, status != 5);
        assert(!automatic.confirmed());
    }
    automatic.begin(0);
    automatic.observe(3000, 4, true);
    automatic.observe(3100, 5, true);
    assert(!automatic.confirmed());
    Detector retry;
    for (int t = 0; t < 5000; t += 100)
        assert(retry.sample(t, true) == Edge::None);
    assert(retry.sample(5000, true) == Edge::Pause);
    for (int t : {5000, 6000, 7000}) {
        retry.retry(t);
        for (int n = t + 100; n < t + 1000; n += 100)
            assert(retry.sample(n, true) == Edge::None);
        assert(retry.sample(t + 1000, true) == (t < 7000 ? Edge::Pause : Edge::None));
    }
    assert(retry.sample(13000, false) == Edge::Resume);
    retry.retry(13100);
    assert(retry.sample(14000, true) == Edge::None);
    Detector broken;
    for (int t = 0; t <= 4000; t += 100)
        assert(broken.sample(t, true) == Edge::None);
    for (int t = 4700; t < 9600; t += 100)
        assert(broken.sample(t, true) == Edge::None);
    assert(decide(false, false, 5, true) == Request::None);
    assert(decide(false, false, 4, true) == Request::Pause);
    assert(decide(true, false, 5, true) == Request::None);
    assert(decide(true, true, 5, false) == Request::None);
    assert(decide(true, true, 5, true) == Request::Play);
    assert(decide(true, true, 4, true) == Request::None);

    assert(oauth::extract(L"https://music.yandex.ru/#access_token=test-123&expires_in=567") == L"test-123");
    assert(oauth::extract(L"https://music.yandex.ru/#foo=bar&access_token=test") == L"test");
    assert(oauth::extract(L"test-token") == L"test-token");
    assert(oauth::extract(L"https://music.yandex.ru.evil.invalid/#access_token=abc").empty());
    assert(oauth::extract(L"https://music.yandex.ru/#access_token=a&access_token=b").empty());
    assert(oauth::extract(L"https://music.yandex.ru/#access_token=abc&error=denied").empty());
    assert(oauth::extract(L"https://music.yandex.ru/").empty());
    assert(!oauth::valid(std::wstring(1201, L'x')));
    app_volume::App player, system;
    player.exeBase = L"yandexmusic";
    system = player;
    system.system = true;
    assert(app_volume::MatchMedia(L"YandexMusic.exe", L"Yandex Music", {system, player}) == 1);
    assert(app_volume::MatchMedia(L"YandexMusic.exe", L"Yandex Music", {system}) == -1);
    {
        app_volume::SessionInfo a, b, other;
        a.exePath = L"C:\\Music\\YandexMusic.exe";
        a.active = true;
        a.volume = .35f;
        a.muted = true;
        b = a;
        b.active = false;
        b.volume = .8f;
        b.muted = false;
        other.exePath = L"C:\\Browser.exe";
        auto grouped = app_volume::Group({a, b, other});
        assert(grouped.size() == 2);
        auto selected = app_volume::MatchMedia(L"YandexMusic.exe", L"Yandex Music", grouped);
        assert(selected >= 0);
        const auto& music = grouped[selected];
        assert(music.sessions == 2 && music.active && !music.muted);
        assert(app_volume::ToPercent(music.volume) == 35);
        assert(app_volume::PercentAt(50, 10, 90) == 50);
    }
    int rem = 0;
    assert(app_volume::ApplyWheel(50, 120, rem) == 52);
    assert(musicName(L"Яндекс Музыка.exe") && musicName(L"ЯНДЕКС.МУЗЫКА"));
    assert(musicName(L"Yandex_Music.exe") && musicName(L"YandexMusic.exe"));
    assert(!musicName(L"YandexBrowser.exe") && !musicName(L"MusicBar.exe"));
    Song s{L"Title", L"Artist", L""};
    Hit a{{L"Title", L"Artist", L"A"}, L"123", L"42"}, b = a;
    b.song.album = L"B";
    b.id = L"124";
    assert(!resolve(s, {a, b}, {}));
    assert(resolve(s, {a, b}, {{b.id, b.albumId}})->id == b.id);
    assert(!resolve(s, {a, b}, {{a.id, a.albumId}, {b.id, b.albumId}}));
    assert(!resolve(s, {a, b}, {{a.id, L"999"}}));
    assert(hasPlaylist({{L"123", L"A"}}, L"123"));
    assert(!hasPlaylist({{L"123", L"A"}}, L"124"));
    assert(!hasPlaylist({{L"../", L"A"}}, L"../"));
    assert(menuText(L"R&B\t").substr(0, 4) == L"R&&B");
    assert(!match(s, {}));
    assert(!match(s, {a, b}));
    assert(match(a.song, {b, a})->id == a.id);
    assert(match(s, {a, a}));
    assert(!match({}, {a}));
    assert(diff(a) == LR"([{"op":"insert","at":0,"tracks":[{"id":"123","albumId":"42"}]}])");
    a.id = L"x";
    assert(!match(s, {a}));
    assert(diff(a).empty());
}
