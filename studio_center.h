#include "resource_ids.h"
#pragma once
#include "hub/studio_menu.h"

namespace musicbar::center {
inline HWND window{};
inline int page = 0, hover = -1;
inline dialogs::Skin skin{IDD_MB_CENTER, true};
inline constexpr auto bg = kui::theme::background, rail = kui::theme::sidebar, ink = kui::theme::text,
                      sub = kui::theme::secondary;
inline constexpr ui18::Label pages[] = {ui18::General,   ui18::Appearance, ui18::Controls, ui18::Hotkeys,
                                        ui18::Playlists, ui18::Snoozed,    ui18::Services};
inline constexpr const char* symbols[] = {"sliders", "look", "bar", "keyboard", "playlist", "moon", "device"};
inline constexpr ui18::Label hints[] = {ui18::GeneralHint, ui18::AppearanceHint, ui18::ControlsHint,
                                        ui18::HotkeysHint, ui18::PlaylistsHint,  ui18::SnoozedHint,
                                        ui18::ServicesHint};
inline constexpr ui18::Label buttons[] = {ui18::Previous, ui18::Playback,      ui18::Next,  ui18::Like,
                                          ui18::Snooze,   ui18::AddToPlaylist, ui18::Volume};

struct Item {
    wstring text, value;
    int state = -1;
    bool enabled = true;
};

inline constexpr int maxRows = controls::actions + 3;
inline Item rows[maxRows];

inline int keyRows() {
    return user.empty() ? controls::basicCount : controls::actions;
}

inline float keyY(int i) {
    return 115.f + float(i) * 38.f + (i >= controls::basicCount ? 8.f : 0.f);
}

inline int count = 0;
inline kmenu::Menu style;
inline kui::Col accent;
inline kmenu::StudioFrame lighting;
inline unsigned revisionSeen = 0;
inline ULONGLONG trackStart = 0;
inline bool scrolling = false;
inline constexpr int travelMs = kui::theme::toggleMs;

struct Thumb {
    float from = 0, to = 0;
    ULONGLONG start = 0;

    float value(ULONGLONG now) const {
        float u = std::min(1.f, float(now - start) / float(travelMs));
        return from + (to - from) * u * u * (3 - 2 * u);
    }
};

inline Thumb thumbs[maxRows], hovering[maxRows], pressing[maxRows];

inline void moveThumb(HWND h, Thumb& t, float end) {
    if (t.to == end)
        return;
    auto now = GetTickCount64();
    if (!lighting.motion)
        t = {end, end, 0};
    else {
        t = {t.value(now), end, now};
        SetTimer(h, 2, 10, nullptr);
    }
}

inline int lastPage = -1;
inline wstring song, artist, status;
inline bool wasBusy;
inline wstring keyStatus;
inline int paintedConflict = -1;
inline TimersMenu timers;
inline int timerPage = 0;
inline ULONGLONG timerRefresh = 0;
inline constexpr int tracksPerPage = mb::timed::pageSize;
static_assert(tracksPerPage + 2 <= maxRows);

inline float scale(HWND h) {
    RECT r{};
    GetClientRect(h, &r);
    return std::max(.1f, std::min(r.right / 820.f, r.bottom / 550.f));
}

inline void place(HWND h, int id, float x, float y, float w, float height, bool show) {
    HWND child = GetDlgItem(h, id);
    constexpr UINT flags = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOREDRAW;
    if (!show) {
        SetWindowPos(child, nullptr, 0, 0, 0, 0, flags | SWP_HIDEWINDOW | SWP_NOMOVE | SWP_NOSIZE);
        return;
    }
    float k = scale(h);
    SetWindowPos(child, nullptr, int(x * k), int(y * k), int(w * k), int(height * k), flags | SWP_SHOWWINDOW);
}

inline bool visiblePage(int i) {
    return !user.empty() || (i != 4 && i != 5);
}

inline int buttonIndex(int row) {
    return user.empty() && row == 3 ? 6 : row;
}

inline void layout(HWND h) {
    int slot = 0;
    for (int i = 0; i < 7; i++) {
        bool show = visiblePage(i);
        place(h, IDC_MB_PAGE0 + i, 12, 76.f + 44.f * float(slot), 190, 40, show);
        if (show)
            ++slot;
    }
    for (int i = 0; i < maxRows; i++) {
        bool key = page == 3 && i < keyRows();
        if (i < controls::actions)
            place(h, IDC_MB_KEY0 + i, 465, keyY(i) + 3, 216, 32, key);
        if (key)
            place(h, IDC_MB_ROW0 + i, 695, keyY(i), 92, 38, true);
        else if (page == 3)
            place(h, IDC_MB_ROW0 + i, 244.f + float(i - keyRows()) * 184.f, keyY(keyRows() - 1) + 48, 175, 44,
                  i < count);
        else if (page == 5) {
            if (timers.ids.empty() || i < int(timers.ids.size()))
                place(h, IDC_MB_ROW0 + i, 244, 116.f + 47.f * float(i), 543, 45, i < count);
            else
                place(h, IDC_MB_ROW0 + i, i == int(timers.ids.size()) ? 244.f : 521.f, 450, 266, 38,
                      i < count);
        } else if (page == 0) {
            if (i < 8)
                place(h, IDC_MB_ROW0 + i, 244, 116.f + 45.f * float(i), 543, 44, i < count);
            else
                place(h, IDC_MB_ROW0 + i, i == 8 ? 244.f : 521.f, 476, 266, 44, i < count);
        } else
            place(h, IDC_MB_ROW0 + i, 244, 118.f + 50.f * float(i), 543, 48, i < count);
    }
}

inline void syncSong() {
    const auto& s = now_playing::MenuTrack();
    if (song != s.title || artist != s.artist || !trackStart)
        trackStart = GetTickCount64();
    song = s.title;
    artist = s.artist;
    accent = lighting.accent;
}

inline void populate(HWND h) {
    if (!visiblePage(page))
        page = 6;
    if (page == 0)
        readLaunch();
    bool reset = !lighting.sampled || revisionSeen != styleRevision;
    loadStudio(style);
    revisionSeen = styleRevision;
    if (reset)
        lighting = {};
    lighting.update(style, GetTickCount64(), reset);
    syncSong();
    status = lastStatus;
    wasBusy = busy.load();
    count = 0;
    auto add = [](wstring text, wstring value = L"", int state = -1, bool enabled = true) {
        if (count < maxRows)
            rows[count++] = {text, value, state, enabled};
    };
    switch (page) {
    case 0: {
        add(ui18::StartMusicbarWithWindows(), L"", atLogin());
        const bool available = canLaunch();
        add(ui18::StartThePlayerWithMusicbar(), L"", launchMusic && available, available);
        const bool background = available && launchKey() == L"StartMusicInTray";
        add(ui18::StartThePlayerMinimized(), L"", trayLaunch && background, launchMusic && background);
        add(ui18::WidgetPosition(), ui18::Choose());
        wstring source = audioKey.empty() ? ui18::Automatic() : ui18::Unavailable();
        if (!audioKey.empty())
            for (auto& a : app_volume::Get().apps)
                if (a.key == audioKey)
                    source = a.name.empty() ? a.exeBase : a.name;
        add(ui18::VolumeSource(), source);
        auto label = appId.empty() ? wstring(ui18::Automatic()) : setting(L"PlayerLabel");
        for (auto& s : media_session::Sources())
            if (s.id == appId)
                label = s.name;
        add(ui18::MusicPlayer(), label.empty() ? ui18::SelectedPlayer() : label);
        const int lang = ui18::preference(setting(L"Language"));
        add(ui18::Language(), lang == 0 ? ui18::SystemLanguage() : lang == 1 ? L"Русский" : L"English");
        add(ui18::PauseWhenABrowserPlaysAudio(), L"", browserPause);
        add(ui18::PauseDelay(), std::to_wstring(browser_audio::pauseSeconds.load()) + ui18::SecondsSuffix(),
            -1, browserPause);
        add(ui18::ResumeDelay(), std::to_wstring(browser_audio::resumeSeconds.load()) + ui18::SecondsSuffix(),
            -1, browserPause);
        break;
    }
    case 1:
        add(ui18::MenuAppearance(), style.minimal ? ui18::MinimalName() : ui18::StudioName());
        add(ui18::Animation(),
            style.pulse == 0   ? ui18::Off()
            : style.pulse == 1 ? ui18::GentlePulse()
                               : ui18::FollowAudioLevel(),
            -1, !style.minimal);
        add(ui18::Glow(), std::to_wstring(style.intensity) + L"%", -1, !style.minimal);
        add(ui18::PlayerTransparency(), std::to_wstring(kui::theme::transparency) + L"%");
        break;
    case 2:
        for (int row = 0; row < (user.empty() ? 4 : 7); ++row) {
            int i = buttonIndex(row);
            add(buttons[i](), L"", !!(prefs::current.buttons & (1u << i)));
        }
        break;
    case 3:
        for (int i = 0; i < keyRows(); i++)
            add(ui18::Clear());
        add(ui18::Defaults());
        add(ui18::UndoChanges());
        add(ui18::Save());
        break;
    case 4: {
        wstring selected = ui18::Choose();
        for (auto& p : playlists)
            if (p.kind == kind)
                selected = p.title;
        add(ui18::DefaultPlaylist(), selected, -1, !wasBusy && !playlists.empty());
        if (remote::enabled) {
            add(ui18::RemotePlayList(), ui18::Choose(), -1, !wasBusy && !playlists.empty());
        }
        add(ui18::RefreshList(), std::to_wstring(playlists.size()), -1, !wasBusy && !user.empty());
        break;
    }
    case 5: {
        if (lastPage != 5 || timers.uid != user)
            timerPage = 0;
        timers = TimersMenu{};
        timerRefresh = GetTickCount64() + 60000;
        mb::timed::Entries entries;
        try {
            entries = mb::timed::read(user);
        } catch (...) {
            add(ui18::ErrorReadingTimers(), L"", -1, false);
            break;
        }
        if (entries.empty()) {
            timerPage = 0;
            add(ui18::NoTracks(), L"", -1, false);
            break;
        }
        auto ids = mb::timed::orderedIds(entries);
        const int last = mb::timed::lastPage(ids.size());
        timerPage = std::clamp(timerPage, 0, last);
        const auto now = mb::timed::now();
        for (size_t n = size_t(timerPage) * tracksPerPage; n < ids.size() && count < tracksPerPage; ++n) {
            const auto& e = entries.at(ids[n]);
            timers.ids.push_back(ids[n]);
            add(e.title.empty() ? ids[n] : e.title, timeLeft(e.until, now), -1, !wasBusy);
        }
        if (last) {
            const auto pageNumber = std::to_wstring(timerPage + 1) + L" / " + std::to_wstring(last + 1);
            add(ui18::Previous(), pageNumber, -1, timerPage > 0);
            add(ui18::Next(), L"", -1, timerPage < last);
        }
        break;
    }
    case 6:
        add(user.empty() ? ui18::YandexMusic() : ui18::YandexMusicSwitchAccount(),
            user.empty() ? ui18::Connect() : account, -1, !wasBusy);
        if (!user.empty()) {
            add(ui18::CheckCurrentTrack(), L"", -1, !wasBusy && !user.empty());
            add(ui18::Disconnect(), L"", -1, !wasBusy);
            add(ui18::LinkedLaunch(), L"", ynison::startup::optedIn(), ynison::native::enabled && !wasBusy);
            add(ui18::CheckPlayerSync(), L"", -1, ynison::native::enabled && !wasBusy);
        } else if (!savedUid.empty())
            add(ui18::Disconnect(), L"", -1, !wasBusy);
        break;
    }
    // Keep native hotkey fields and owner-drawn rows in the same frame.
    const bool switching = lastPage != page;
    const bool freeze = switching && IsWindowVisible(h);
    if (freeze)
        SendMessageW(h, WM_SETREDRAW, FALSE, 0);
    layout(h);
    for (int i = 0; i < maxRows; i++) {
        if (i < 7)
            SetDlgItemTextW(h, IDC_MB_PAGE0 + i, pages[i]());
        if (i < count) {
            auto& r = rows[i];
            if (r.state >= 0) {
                if (lastPage != page || !lighting.motion) {
                    thumbs[i] = {float(r.state), float(r.state), 0};
                    hovering[i] = {};
                    pressing[i] = {};
                } else
                    moveThumb(h, thumbs[i], float(r.state));
            }
            auto label =
                r.text + (r.state >= 0 ? (r.state ? ui18::OnSuffix() : ui18::OffSuffix()) : L" " + r.value);
            if (page == 6 && i == 3)
                label += wstring(L". ") + ui18::SyncHint();
            SetDlgItemTextW(h, IDC_MB_ROW0 + i, label.c_str());
            EnableWindow(GetDlgItem(h, IDC_MB_ROW0 + i), r.enabled);
        }
    }
    lastPage = page;
    if (freeze)
        SendMessageW(h, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(h, nullptr, nullptr,
                 RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_NOERASE | (freeze ? RDW_UPDATENOW : 0));
}

inline void footer(HDC dc, float k) {
    kui::Canvas c(int(194 * k + .5f), int(64 * k + .5f), k);
    c.Clear(rail);
    scrolling = false;
    auto line = [&](const wstring& text, int y, int size, int weight, kui::Col color) {
        int extra = std::max(0, c.P(c.Width(text, float(size), weight)) - c.P(170));
        if (!extra || !lighting.motion) {
            c.Text(text, 8, float(y), 170, 22, float(size), weight, color);
            return;
        }
        scrolling = true;
        int shift = player::scroll(extra, (GetTickCount64() - trackStart) / 1000., k);
        c.Clip(8, float(y), 170, 22);
        c.Text(text, 8 - shift / k, float(y), 0, 22, float(size), weight, color);
        c.Unclip();
        if (!c.px)
            return;
        for (int j = 0; j < c.P(10); j++) {
            float fade = 1.f - j / (10 * k);
            for (int row = c.P(float(y)); row < std::min(c.h, c.P(float(y + 22))); row++) {
                auto p = c.px + row * c.w;
                if (shift && c.P(8) + j < c.w)
                    p[c.P(8) + j] = kui::Mix(p[c.P(8) + j], rail, fade);
                if (shift < extra && j < c.P(178) && c.P(178) - 1 - j < c.w)
                    p[c.P(178) - 1 - j] = kui::Mix(p[c.P(178) - 1 - j], rail, fade);
            }
        }
    };
    line(song.empty() ? L"MusicBar" : song, 4, 14, 600, ink);
    line(song.empty() ? ui18::NoTrack() : artist, 28, 13, 400, sub);
    c.Blit(dc, c.P(15), c.P(473));
}

inline void paint(HWND h, HDC dc) {
    RECT r{};
    GetClientRect(h, &r);
    if (!r.right || !r.bottom)
        return;
    float k = scale(h);
    kui::Canvas c(r.right, r.bottom, k);
    c.Clear(bg);
    c.Box(0, 0, 214, r.bottom / k, 0, rail);
    if (!style.minimal && c.px) {
        const float strength = lighting.glow * .62f;
        const int bottom = std::min(c.h, c.P(108)), right = std::min(c.w, c.P(790));
        for (int y = 0; y < bottom; ++y)
            for (int x = c.P(214); x < right; ++x) {
                float dx = (x / k - 247) / 540.f, dy = y / (k * 108.f);
                float a = 1 - dx * dx - dy * dy;
                if (a > 0)
                    c.px[y * c.w + x] = kui::Mix(bg, accent, strength * a * a);
            }
    }
    c.Box(213, 0, 1, r.bottom / k, 0, kui::XA(0xffffff, .07f));
    c.Hicon(appIcon(c.P(34)), 22, 22, 34);
    c.Text(L"MusicBar", 65, 21, 140, 36, 19, 700, ink);
    c.Text(pages[page](), 246, 29, 530, 38, 26, 600, ink);
    c.Text(hints[page](), 247, 71, 545, 22, 14, 400, sub, kui::Left, kui::Body);
    c.Box(246, 108, 540, 1, 0, kui::XA(0xffffff, .09f));
    c.Box(24, 464, 165, 1, 0, kui::XA(0xffffff, .08f));
    if (page == 1) {
        c.Text(ui18::MenuPreview(), 246, 337, 480, 26, 14, 600, ink);
        kmenu::StudioFrame sample{};
        sample.palette = lighting.palette;
        sample.accent = accent;
        sample.title = song;
        sample.artist = artist;
        sample.playing = now_playing::MenuTrack().playing;
        sample.glow = lighting.glow;
        kui::Canvas tile(c.P(322), c.P(162), k);
        tile.Clear(0);
        tile.Box(10, 10, 302, 142, kui::theme::popupRadius, sample.palette.card);
        sample.header(tile, 10, 302, 142, kui::theme::popupRadius);
        tile.Box(16, 74, 290, 32, 7, kui::Fade(accent, .1f));
        tile.Icon("settings", 29, 82, 16, accent);
        tile.Text(ui18::Settings(), 56, 74, 218, 32, 13, 500, ink);
        tile.Icon("playlist", 29, 119, 16, sub);
        tile.Text(ui18::Playlists(), 56, 111, 218, 32, 13, 400, ink);
        c.Stamp(tile, 236, 360, 0);
    }
    if (page == 3) {
        for (int i = 0; i < keyRows(); i++)
            c.Text(prefs::labels[controls::actionAt(i)](), 248, keyY(i), 210, 38, 15, 400, ink, kui::Left,
                   kui::Body);
        if (keyRows() > controls::basicCount)
            c.Box(246, keyY(controls::basicCount) - 4, 540, 1, 0, kui::XA(0xffffff, .09f));
        paintedConflict = prefs::conflict;
        const auto hint = paintedConflict >= 0
                              ? wstring(ui18::HotkeyInUse()) + prefs::labels[paintedConflict]()
                              : keyStatus;
        c.Text(hint, 247, keyY(keyRows() - 1) + 95, 520, 22, 13, 400, accent);
    }
    if (page == 5)
        c.Text(wasBusy ? ui18::RequestInProgress() : status, 247, 496, 524, 30, 13, 400, sub);
    if ((page == 6 && count <= 5) || page == 4)
        c.Para(wasBusy ? ui18::RequestInProgress() : status, 247, 408, 524, 13, 20, 400, sub, kui::Left, 4);
    c.Blit(dc, 0, 0);
    footer(dc, k);
}

inline bool slider(int i) {
    return page == 1 && (i == 2 || i == 3);
}

inline int limit(int i) {
    return i == 2 ? 100 : appearance::maxTransparency;
}

inline int valueOf(int i) {
    return i == 2 ? style.intensity : kui::theme::transparency;
}

inline constexpr float trackLeft = 261, trackRight = 68;

inline void draw(HWND h, const DRAWITEMSTRUCT& d) {
    int id = int(d.CtlID);
    bool nav = id < IDC_MB_ROW0;
    int i = id - (nav ? IDC_MB_PAGE0 : IDC_MB_ROW0);
    if (i < 0 || i >= (nav ? 7 : count))
        return;
    float k = scale(h);
    kui::Canvas c(d.rcItem.right, d.rcItem.bottom, k);
    float w = c.w / k, height = c.h / k, mid = height / 2;
    bool selected = nav && page == i, hot = hover == id, down = d.itemState & ODS_SELECTED;
    auto fg = (d.itemState & ODS_DISABLED) ? kui::X(0x78787f) : selected ? accent : ink;
    c.Clear(nav ? rail : bg);
    bool toggle = !nav && rows[i].state >= 0;
    if (toggle) {
        float a = hovering[i].value(GetTickCount64());
        if (a > 0)
            c.Box(0, 0, w, height, kui::theme::controlRadius, kui::Fade(ink, .05f * a));
    } else if (selected || hot || down)
        c.Box(0, 0, w, height, kui::theme::controlRadius,
              kui::Fade(selected ? accent : ink, down       ? .17f
                                                 : selected ? .12f
                                                            : .055f));
    if (nav) {
        c.Icon(symbols[i], 14, mid - 9, 18, selected ? accent : sub);
        c.Text(pages[i](), 45, 0, w - 50, height, 14, selected ? 600 : 400, fg);
    } else {
        auto& r = rows[i];
        bool save = page == 3 && i == count - 1;
        if (save)
            c.Box(0, 4, w, height - 8, 8, kui::Fade(accent, hot ? .22f : .13f));
        if (slider(i)) {
            float span = w - trackLeft - trackRight;
            float x = trackLeft + span * float(valueOf(i)) / float(limit(i));
            auto color = r.enabled ? accent : kui::X(0x606068);
            if (i == 3) {
                c.Text(r.text, 10, 1, trackLeft - 18, 24, 15, 400, fg, kui::Left, kui::Body);
                c.Text(ui18::BackgroundScope(), 10, 23, trackLeft - 18, 21, 12, 400, sub, kui::Left,
                       kui::Body);
            } else
                c.Text(r.text, 10, 0, trackLeft - 18, height, 15, 400, fg, kui::Left, kui::Body);
            c.Box(trackLeft, mid - 2, span, 4, 2, kui::X(0x434349));
            if (x > trackLeft)
                c.Box(trackLeft, mid - 2, x - trackLeft, 4, 2, color);
            if (hot && r.enabled)
                c.Disc(x, mid, 12, kui::Fade(color, .16f));
            c.Disc(x, mid, 7, color);
            c.Text(r.value, w - 56, 0, 46, height, 14, 500, r.enabled ? ink : fg, kui::Right, kui::Body);
        } else if (page == 5) {
            if (i >= int(timers.ids.size()) && !timers.ids.empty()) {
                c.Text(r.text, 10, 0, w - 100, height, 14, 500, fg, kui::Left, kui::Body);
                c.Text(r.value, w - 92, 0, 82, height, 13, 400, sub, kui::Right, kui::Body);
            } else {
                c.Text(r.text, 10, 0, w - 180, height, 15, 400, fg, kui::Left, kui::Body);
                c.Text(r.value, w - 164, 0, 154, height, 14, 400, sub, kui::Right, kui::Body);
            }
        } else if (page == 0 && i >= 8) {
            c.Text(r.text, 10, 0, w - 100, height, 14, 400, fg, kui::Left, kui::Body);
            c.Text(r.value, w - 90, 0, 54, height, 14, 500, r.enabled ? sub : fg, kui::Right, kui::Body);
        } else if (page == 6 && i == 3) {
            c.Text(r.text, 10, 0, w - 78, height * .55f, 15, 500, fg, kui::Left, kui::Body);
            c.Text(ui18::SyncHint(), 10, height * .49f, w - 78, height * .46f, 12, 400, sub, kui::Left,
                   kui::Body);
        } else
            c.Text(r.text, 10, 0, w - (r.value.empty() ? 20 : 260), height, 15, save ? 600 : 400,
                   save ? accent : fg, kui::Left, kui::Body);
        if (r.state >= 0) {
            auto now = GetTickCount64();
            float t = thumbs[i].value(now);
            float over = r.enabled ? hovering[i].value(now) : 0;
            float push = pressing[i].value(now);
            auto fill = kui::Mix(kui::X(0x45454c), r.enabled ? accent : kui::X(0x676770), t);
            float x = w - 41 + 20 * t;
            c.Box(w - 55, mid - 14, 48, 28, 14, kui::Fade(accent, .10f * over));
            c.Box(w - 52, mid - 11, 42, 22, 11, kui::Mix(fill, ink, .1f * over));
            c.Ring(w - 52, mid - 11, 42, 22, 11, 1, kui::XA(0xffffff, .1f + .15f * over));
            float radius = 7.8f + .65f * over;
            float stretch = 1.1f * push + 2.6f * t * (1 - t);
            float half = radius + stretch;
            c.Box(x - half - 1, mid - radius - .5f, 2 * half + 2, 2 * radius + 2, radius + 1,
                  kui::XA(0, .27f));
            c.Box(x - half, mid - radius, 2 * half, 2 * radius, radius, kui::Mix(ink, bg, t));
        } else if (page != 5 && !slider(i) && !(page == 0 && i >= 8) && !r.value.empty()) {
            c.Text(r.value, w - 252, 0, 214, height, 14, 400, r.enabled ? sub : fg, kui::Right, kui::Body);
        }
        if (page != 3 && page != 5 && !slider(i) && r.state < 0 && r.enabled)
            c.Icon("next", w - 25, mid - 6, 12, sub);
        if (page != 3 && !(page == 0 && i >= 8) && i < count - 1)
            c.Box(8, height - 1, w - 16, 1, 0, kui::XA(0xffffff, .065f));
    }
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT))
        c.Ring(1, 1, w - 2, height - 2, 7, 1, accent);
    c.Blit(d.hDC, 0, 0);
}

inline int pick(HWND h, int row, HMENU m) {
    RECT r{};
    GetWindowRect(GetDlgItem(h, IDC_MB_ROW0 + row), &r);
    kmenu::Menu menu;
    loadStudio(menu);
    menu.menu = m;
    menu.compact = true;
    const auto cmd = kmenu::Show(menu, h, {r.right, r.bottom}, nullptr, false, true);
    return !mb::stopping && window == h && IsWindow(h) ? int(cmd) : 0;
}

inline int choose(HWND h, int row, const std::vector<wstring>& names, int selected) {
    HMENU m = CreatePopupMenu();
    for (int i = 0; i < int(names.size()); i++)
        AppendMenuW(m, MF_STRING | (i == selected ? MF_CHECKED : 0), i + 1, mb::menuText(names[i]).c_str());
    int result = pick(h, row, m);
    DestroyMenu(m);
    return result - 1;
}

inline void keys(HWND h, const controls::Options& o) {
    for (int i = 0; i < controls::actions; i++)
        SendDlgItemMessageW(h, IDC_MB_KEY0 + i, HKM_SETHOTKEY, o.keys[controls::actionAt(i)], 0);
}

inline void action(HWND h, int i) {
    if (i < 0 || i >= count || !rows[i].enabled)
        return;
    switch (page) {
    case 0:
        if (i == 0)
            toggleStartup();
        if (i == 1)
            toggleSelectedLaunch();
        if (i == 2)
            toggleTrayLaunch();
        if (i == 3) {
            auto root = CreatePopupMenu();
            if (!root)
                break;
            now_playing::FillPosition(root);
            int cmd = pick(h, i, root);
            DestroyMenu(root);
            if (cmd)
                now_playing::Command(cmd);
        }
        if (i == 4) {
            std::vector<wstring> names{ui18::Automatic()}, ids{L""};
            int selected = audioKey.empty() ? 0 : -1;
            for (auto& a : app_volume::Get().apps)
                if (!a.system && !a.key.empty()) {
                    if (a.key == audioKey)
                        selected = int(ids.size());
                    names.push_back(a.name.empty() ? a.exeBase : a.name);
                    ids.push_back(a.key);
                }
            int n = choose(h, i, names, selected);
            if (n >= 0)
                selectAudio(ids[n]);
        }
        if (i == 5) {
            std::vector<wstring> names{ui18::Automatic()}, ids{L""};
            int selected = 0;
            for (auto& s : media_session::Sources()) {
                if (s.id == appId)
                    selected = int(ids.size());
                names.push_back(s.name);
                ids.push_back(s.id);
            }
            if (!appId.empty() && !selected) {
                selected = int(ids.size());
                ids.push_back(appId);
                names.push_back(rows[5].value + ui18::Inactive());
            }
            int n = choose(h, i, names, selected);
            if (n >= 0 && ids[n] != appId) {
                if (!WritePrivateProfileStringW(L"MusicBar", L"AppId", ids[n].c_str(), ini.c_str())) {
                    notify(ui18::CouldNotSavePlayerSelection());
                    break;
                }
                appId = ids[n];
                WritePrivateProfileStringW(L"MusicBar", L"PlayerLabel", names[n].c_str(), ini.c_str());
                cold::finish();
                stopStartupWatch();
                readLaunch();
                media_session::SelectSource(appId);
            }
        }
        if (i == 6) {
            int selected = ui18::preference(setting(L"Language"));
            int n = choose(h, i, {ui18::SystemLanguage(), L"Русский", L"English"}, selected);
            if (n < 0 || n == selected)
                break;
            const wchar_t* code = n == 0 ? L"system" : n == 1 ? L"ru" : L"en";
            if (!WritePrivateProfileStringW(L"MusicBar", L"Language", code, ini.c_str())) {
                notify(ui18::CouldNotSaveLanguage());
                break;
            }
            applyLanguage();
            SetWindowTextW(h, ui18::SettingsTitle());
            lastStatus.clear();
            keyStatus.clear();
            tray(NIM_MODIFY);
            volume_popup::Close();
            refresh();
        }
        if (i == 7)
            toggleBrowser();
        if (i == 8 || i == 9) {
            std::vector<wstring> names;
            int selected = -1;
            for (int sec : browser_audio::delays) {
                if (sec == (i == 8 ? browser_audio::pauseSeconds : browser_audio::resumeSeconds).load())
                    selected = int(names.size());
                names.push_back(std::to_wstring(sec) + ui18::SecondsSuffix());
            }
            int n = choose(h, i, names, selected);
            if (n >= 0)
                setDelay(i == 8, n);
        }
        break;
    case 1: {
        if (slider(i))
            break;
        int n = i == 0
                    ? choose(h, i, {ui18::StudioName(), ui18::MinimalName()}, style.minimal)
                    : choose(h, i, {ui18::Off(), ui18::GentlePulse(), ui18::FollowAudioLevel()}, style.pulse);
        if (n >= 0)
            saveStudio((i == 0 ? 40 : 42) + n);
        break;
    }
    case 2: {
        auto o = prefs::current;
        o.buttons ^= 1u << buttonIndex(i);
        prefs::commit(h, o);
        break;
    }
    case 3:
        keyStatus.clear();
        if (i < keyRows())
            SendDlgItemMessageW(h, IDC_MB_KEY0 + i, HKM_SETHOTKEY, 0, 0);
        else if (i == keyRows())
            keys(h, controls::Options{});
        else if (i == keyRows() + 1)
            keys(h, prefs::current);
        else {
            auto o = prefs::current;
            for (int j = 0; j < keyRows(); j++)
                o.keys[controls::actionAt(j)] =
                    WORD(SendDlgItemMessageW(h, IDC_MB_KEY0 + j, HKM_GETHOTKEY, 0, 0));
            keyStatus = prefs::commit(h, o) ? ui18::HotkeysSaved() : ui18::ChangesNotSaved();
        }
        break;
    case 4:
        if (i == 0 || (remote::enabled && i == 1)) {
            std::vector<wstring> names;
            int selected = -1;
            for (auto& p : playlists) {
                if (names.size() >= 50000)
                    break;
                if (p.kind == kind)
                    selected = int(names.size());
                names.push_back(p.title);
            }
            int n = choose(h, i, names, selected);
            if (n >= 0 && size_t(n) < playlists.size()) {
                if (i == 0)
                    accountChoice(IDM_MB_PLAYLIST + n);
                else
                    remote::start(ynison::Mode::Playlist, playlists[n].kind);
            }
        } else if (i == (remote::enabled ? 2 : 1))
            accountChoice(11);
        else
            page = 6;
        break;
    case 5:
        if (i < int(timers.ids.size()))
            timers.select(IDM_MB_TIMER + i);
        else if (i == int(timers.ids.size()))
            --timerPage;
        else
            ++timerPage;
        break;
    case 6:
        if (i == 3 && !user.empty())
            toggleLinked(h);
        else if (i == 4 && !user.empty())
            remote::start(ynison::Mode::TrackId);
        else
            accountChoice(i == 0 ? 10 : i == 1 && !user.empty() ? 12 : 13);
        break;
    }
}

inline HWND dragging{};

inline void adjustSlider(HWND child, int i, int value, bool commit) {
    HWND h = GetParent(child);
    value = std::clamp(value, 0, limit(i));
    if (value != valueOf(i)) {
        if (i == 2)
            style.intensity = kui::theme::glowPercent = value;
        else
            kui::theme::transparency = value;
        auto& r = rows[i];
        r.value = std::to_wstring(value) + L"%";
        SetWindowTextW(child, (r.text + L" " + r.value).c_str());
        lighting.update(style, GetTickCount64());
        InvalidateRect(child, nullptr, FALSE);
        InvalidateRect(h, nullptr, FALSE);
        refresh();
    }
    if (commit) {
        const auto key = i == 2 ? L"MenuGlow" : L"PlayerTransparency";
        if (!WritePrivateProfileStringW(L"MusicBar", key, std::to_wstring(value).c_str(), ini.c_str())) {
            populate(h);
            refresh();
            notify(ui18::CouldNotSaveAppearance());
        } else
            revisionSeen = ++styleRevision;
    }
}

inline void dragTo(HWND child, int i, LPARAM l) {
    RECT area{};
    GetClientRect(child, &area);
    float k = scale(GetParent(child));
    int left = int(trackLeft * k + .5f);
    int width = int(area.right) - left - int(trackRight * k + .5f);
    adjustSlider(child, i, appearance::position(int(short(LOWORD(l))) - left, width, limit(i)), false);
}

inline bool processing = false;

inline LRESULT CALLBACK watch(HWND child, UINT msg, WPARAM w, LPARAM l, UINT_PTR subclassId, DWORD_PTR) {
    if (msg == WM_NCDESTROY) {
        RemoveWindowSubclass(child, watch, subclassId);
        return DefSubclassProc(child, msg, w, l);
    }
    int id = GetDlgCtrlID(child);
    int i = id - IDC_MB_ROW0;
    if (slider(i) && i < count && rows[i].enabled) {
        switch (msg) {
        case WM_GETDLGCODE:
            return DefSubclassProc(child, msg, w, l) | DLGC_WANTARROWS;
        case WM_KEYDOWN: {
            int v = valueOf(i);
            if (w == VK_HOME)
                v = 0;
            else if (w == VK_END)
                v = limit(i);
            else if (w == VK_LEFT || w == VK_DOWN)
                --v;
            else if (w == VK_RIGHT || w == VK_UP)
                ++v;
            else
                break;
            adjustSlider(child, i, v, true);
            return 0;
        }
        case WM_LBUTTONDBLCLK:
        case WM_LBUTTONDOWN:
            SetFocus(child);
            SetCapture(child);
            if (GetCapture() == child) {
                dragging = child;
                dragTo(child, i, l);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (dragging == child) {
                dragTo(child, i, l);
                return 0;
            }
            break;
        case WM_LBUTTONUP:
            if (dragging == child) {
                dragTo(child, i, l);
                ReleaseCapture();
            }
            return 0;
        case WM_CANCELMODE:
            if (dragging == child)
                ReleaseCapture();
            break;
        }
    }
    if (msg == WM_CAPTURECHANGED && dragging == child) {
        dragging = nullptr;
        if (slider(i))
            adjustSlider(child, i, valueOf(i), true);
    }
    if (i >= 0 && i < count && rows[i].state >= 0) {
        if (msg == WM_MOUSEMOVE || msg == WM_MOUSELEAVE)
            moveThumb(GetParent(child), hovering[i], msg == WM_MOUSEMOVE ? 1.f : 0.f);
        if (msg == BM_SETSTATE || msg == WM_CAPTURECHANGED)
            moveThumb(GetParent(child), pressing[i], msg == BM_SETSTATE && w ? 1.f : 0.f);
    }
    if (dialogs::shortcut(id)) {
        if (msg == WM_SETFOCUS && !prefs::editing) {
            prefs::editing = true;
            prefs::clear();
        }
        if (msg == WM_KILLFOCUS && prefs::editing) {
            prefs::editing = false;
            prefs::activate();
        }
    } else if (msg == WM_MOUSEMOVE && hover != id) {
        hover = id;
        TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, child, 0};
        TrackMouseEvent(&event);
        InvalidateRect(child, nullptr, FALSE);
    } else if (msg == WM_MOUSELEAVE) {
        if (hover == id)
            hover = -1;
        InvalidateRect(child, nullptr, FALSE);
    }
    return DefSubclassProc(child, msg, w, l);
}

inline void sizeWindow(HWND h, RECT work, UINT dpi) {
    RECT a{0, 0, MulDiv(820, dpi, 96), MulDiv(550, dpi, 96)};
    AdjustWindowRectExForDpi(&a, DWORD(GetWindowLongPtrW(h, GWL_STYLE)), FALSE,
                             DWORD(GetWindowLongPtrW(h, GWL_EXSTYLE)), dpi);
    LONG w = std::min(a.right - a.left, work.right - work.left);
    LONG height = std::min(a.bottom - a.top, work.bottom - work.top);
    SetWindowPos(h, nullptr, (work.left + work.right - w) / 2, (work.top + work.bottom - height) / 2, w,
                 height, SWP_NOZORDER | SWP_NOACTIVATE);
}

inline INT_PTR CALLBACK procedure(HWND h, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_INITDIALOG: {
        window = h;
        windowIcons(h);
        SetWindowTextW(h, ui18::SettingsTitle());
        hover = -1;
        keyStatus.clear();
        lastPage = -1;
        trackStart = 0;
        lighting = {};
        BOOL dark = TRUE;
        COLORREF bar = kui::Ref(bg);
        DwmSetWindowAttribute(h, 20, &dark, sizeof(dark));
        DwmSetWindowAttribute(h, 35, &bar, sizeof(bar));
        MONITORINFO mi{sizeof(mi)};
        POINT pt{};
        GetCursorPos(&pt);
        if (GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi))
            sizeWindow(h, mi.rcWork, GetDpiForWindow(h));
        for (int i = 0; i < maxRows; i++) {
            if (i < 7)
                SetWindowSubclass(GetDlgItem(h, IDC_MB_PAGE0 + i), watch, 2, 0);
            SetWindowSubclass(GetDlgItem(h, IDC_MB_ROW0 + i), watch, 2, 0);
            if (i < controls::actions) {
                HWND key = GetDlgItem(h, IDC_MB_KEY0 + i);
                SetWindowSubclass(key, dialogs::child, 1, reinterpret_cast<DWORD_PTR>(&skin));
                SetWindowSubclass(key, watch, 2, 0);
            }
        }
        keys(h, prefs::current);
        populate(h);
        SetTimer(h, 1, kui::theme::frameMs, nullptr);
        SetFocus(GetDlgItem(h, IDC_MB_PAGE0 + page));
        return FALSE;
    }
    case WM_ERASEBKGND:
        return TRUE;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(h, &ps);
        float k = scale(h);
        if (ps.rcPaint.top >= int(470 * k) && ps.rcPaint.right <= int(211 * k))
            footer(dc, k);
        else
            paint(h, dc);
        EndPaint(h, &ps);
        return TRUE;
    }
    case WM_DRAWITEM:
        if (w >= IDC_MB_PAGE0 && w < IDC_MB_ROW0 + maxRows) {
            draw(h, *reinterpret_cast<DRAWITEMSTRUCT*>(l));
            return TRUE;
        }
        break;
    case WM_SIZE:
        if (w == SIZE_MINIMIZED) {
            if (!kmenu::Open())
                app_volume::MenuPeak({});
        } else if (window) {
            layout(h);
            RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        }
        break;
    case WM_SETTINGCHANGE:
        lighting.motion = !kui::MotionOff();
        InvalidateRect(h, nullptr, FALSE);
        break;
    case WM_DPICHANGED: {
        windowIcons(h);
        auto r = *reinterpret_cast<RECT*>(l);
        SetWindowPos(h, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        layout(h);
        RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
        return TRUE;
    }
    case WM_ACTIVATE:
        if (window && LOWORD(w) != WA_INACTIVE && !processing && !dragging)
            populate(h);
        break;
    case WM_TIMER: {
        auto now = GetTickCount64();
        if (w == 2) {
            bool moving = false;
            for (int i = 0; i < count; i++) {
                if (rows[i].state < 0)
                    continue;
                bool repaint = false;
                for (Thumb* t : {&thumbs[i], &hovering[i], &pressing[i]}) {
                    if (!t->start)
                        continue;
                    repaint = true;
                    if (now - t->start >= travelMs)
                        *t = {t->to, t->to, 0};
                    else
                        moving = true;
                }
                if (repaint)
                    InvalidateRect(GetDlgItem(h, IDC_MB_ROW0 + i), nullptr, FALSE);
            }
            if (!moving)
                KillTimer(h, 2);
        }
        if (w != 1 || IsIconic(h) || !IsWindowVisible(h))
            return TRUE;
        if (page == 3 && paintedConflict != prefs::conflict)
            InvalidateRect(h, nullptr, FALSE);
        if (!dragging && !processing &&
            ((page == 5 && now >= timerRefresh) || revisionSeen != styleRevision || wasBusy != busy.load() ||
             status != lastStatus)) {
            populate(h);
            return TRUE;
        }
        bool dirty = false;
        if (now - lighting.sampled >= 70) {
            dirty = lighting.update(style, now);
            if (dirty) {
                auto old = accent;
                syncSong();
                RedrawWindow(h, nullptr, nullptr,
                             RDW_INVALIDATE | (old != accent ? RDW_ALLCHILDREN : RDW_NOCHILDREN));
            }
        }
        if (!dirty && scrolling) {
            float k = scale(h);
            RECT area{LONG(15 * k + .5f), LONG(473 * k + .5f), LONG(209 * k + .5f), LONG(537 * k + .5f)};
            InvalidateRect(h, &area, FALSE);
        }
        return TRUE;
    }
    case WM_COMMAND: {
        int id = LOWORD(w);
        if (dialogs::shortcut(id) && HIWORD(w) == EN_CHANGE) {
            keyStatus.clear();
            InvalidateRect(h, nullptr, FALSE);
            return TRUE;
        }
        if (id == IDCANCEL) {
            SendMessageW(h, WM_CLOSE, 0, 0);
            return TRUE;
        }
        if (processing || HIWORD(w) != BN_CLICKED)
            return FALSE;
        if (id == IDOK) {
            id = GetDlgCtrlID(GetFocus());
            if (dialogs::shortcut(id)) {
                id = IDC_MB_ROW0 + count - 1;
                SetFocus(GetDlgItem(h, id));
            }
        }
        if (id >= IDC_MB_PAGE0 && id <= IDC_MB_PAGE6 && visiblePage(id - IDC_MB_PAGE0)) {
            page = id - IDC_MB_PAGE0;
            populate(h);
            return TRUE;
        }
        if (id >= IDC_MB_ROW0 && id < IDC_MB_ROW0 + maxRows) {
            processing = true;
            action(h, id - IDC_MB_ROW0);
            processing = false;
            if (!mb::stopping && window == h && IsWindow(h))
                populate(h);
            return TRUE;
        }
        break;
    }
    case WM_CLOSE:
        if (!processing)
            DestroyWindow(h);
        return TRUE;
    case WM_DESTROY:
        dragging = nullptr;
        KillTimer(h, 1);
        KillTimer(h, 2);
        if (!kmenu::Open())
            app_volume::MenuPeak({});

        if (prefs::editing) {
            prefs::editing = false;
            prefs::activate();
        }
        kui::Trim();
        window = nullptr;
        return TRUE;
    }
    return FALSE;
}

inline void open(int section = -1) {
    if (processing)
        return;
    if (section >= 0)
        page = section;
    if (!window) {
        if (!CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_MB_CENTER), owner, procedure,
                                0)) {
            notify(ui18::CouldNotOpenSettings());
            return;
        }
    } else {
        populate(window);
        SetFocus(GetDlgItem(window, IDC_MB_PAGE0 + page));
    }
    ShowWindow(window, IsIconic(window) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(window);
}
}
