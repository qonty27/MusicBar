// Included in now_playing.cpp, alongside the strip's UI-thread state.
namespace card {
constexpr int W = 448;
int H = 382;
bool library = false;

enum Item {
    None,
    Settings,
    Power,
    Seek,
    Like,
    Snooze,
    Add,
    Normal,
    Discover,
    Track,
    PlayList,
    Upcoming,
    Back,
    Toggle,
    Forward,
    Mute,
    Volume
};

struct Area {
    int x, y, w, h;
};

constexpr Area areas[] = {{},
                          {354, 22, 38, 38},
                          {396, 22, 38, 38},
                          {14, 76, 420, 22},
                          {18, 124, 132, 64},
                          {158, 124, 132, 64},
                          {298, 124, 132, 64},
                          {21, 226, 134, 34},
                          {157, 226, 134, 34},
                          {293, 226, 134, 34},
                          {18, 272, 216, 39},
                          {242, 272, 188, 39},
                          {125, 126, 60, 46},
                          {194, 126, 60, 46},
                          {263, 126, 60, 46},
                          {12, 330, 36, 36},
                          {52, 330, 312, 36}};
static_assert(sizeof(areas) / sizeof(Area) == Volume + 1);

constexpr bool shown(int id, bool full) {
    if (id >= Like && id <= Upcoming)
        return full;
    if (id >= Back && id <= Forward)
        return !full;
    return true;
}

constexpr Area bounds(int id, bool full) {
    auto a = areas[id];
    if (!full && (id == Mute || id == Volume))
        a.y -= 142;
    return a;
}

static_assert([] {
    for (bool full : {false, true})
        for (int i = 1; i <= Volume; ++i) {
            if (!shown(i, full))
                continue;
            auto a = bounds(i, full);
            if (a.x < 0 || a.y < 0 || a.w <= 0 || a.h <= 0 || a.x + a.w > W || a.y + a.h > (full ? 382 : 240))
                return false;
            for (int j = 1; j < i; ++j) {
                if (!shown(j, full))
                    continue;
                auto b = bounds(j, full);
                if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h)
                    return false;
            }
        }
    return true;
}());

bool fullCard() {
    return g_snap.active && musicbar::features(g_snap.appId).waves;
}

HWND window = nullptr;
float scale = 1, preview = 0;
int hot = None, pressed = None, focus = None;
media_session::Timeline timeline;
ULONGLONG poll = 0;
unsigned artVersion = 0;
std::wstring seeking, seekArtist, seekAlbum, sourceId;

void startSeek() {
    seeking = g_snap.title;
    seekArtist = g_snap.artist;
    seekAlbum = g_snap.album;
}

bool previewQueue() {
    return !musicbar::upcomingTitles().empty() || !musicbar::upcomingStatus().empty();
}

bool enabled(int id) {
    if (id >= Like && id <= Track && previewQueue())
        return false;
    if (!shown(id, library) || sourceId != g_snap.appId || library != fullCard())
        return false;
    switch (id) {
    case None:
        return false;
    case Back:
        return g_snap.canPrevious;
    case Toggle:
        return !g_snap.active || g_snap.canPlayPause;
    case Forward:
        return g_snap.canNext;
    case Seek:
        return timeline.duration > 0 && timeline.seekable;
    case Mute:
    case Volume:
        return !g_volKey.empty() && g_volPct >= 0;
    case Like:
    case Snooze:
    case Add:
    case Track:
        return g_snap.active && !musicbar::pendingAction();
    default:
        return true;
    }
}

int hit(float x, float y) {
    for (int i = 1; i <= Volume; ++i) {
        auto a = bounds(i, library);
        if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h && enabled(i))
            return i;
    }
    return None;
}

unsigned snapshotRevision = 0;

struct DrawArea {
    float x, y, w, h;
};

constexpr DrawArea drawBounds(int id, bool full) {
    const auto a = bounds(id, full);
    return {float(a.x), float(a.y), float(a.w), float(a.h)};
}

void draw(bool timer = false) {
    if (!window)
        return;
    if (library != fullCard() || sourceId != g_snap.appId) {
        DestroyWindow(window);
        return;
    }
    auto now = GetTickCount64();
    if (artVersion != g_snap.artVersion) {
        artVersion = g_snap.artVersion;
        poll = 0;
    }
    if (!trackGap.until && now >= poll) {
        timeline = media_session::Progress();
        poll = now + 500;
    }
    // Poll progress independently of presentation. Input always forces a new frame.
    const bool saved = library && musicbar::marked(g_snap.title, g_snap.artist, g_snap.album);
    const int action = library ? musicbar::pendingAction() : 0;
    const bool dynamic = action || Flash() > 0 || !notification.empty() || previewQueue();
    const auto state =
        std::make_tuple(snapshotRevision, ui18::english(), saved, timeline.duration, timeline.position,
                        timeline.seekable, g_volPct, g_volMuted, g_volKey.empty(), hot, pressed, focus,
                        action, musicbar::rating(), musicbar::lastWave(), dynamic, kui::theme::minimal,
                        kui::theme::glowPercent, kui::theme::transparency, kui::theme::cover);
    static auto previous = state;
    static bool uploaded = false;
    if (timer && uploaded && !dynamic && state == previous)
        return;
    uploaded = false;
    kui::Canvas cv(int(W * scale + .5f), int(H * scale + .5f), scale);
    if (!cv.px)
        return;
    cv.Clear(0);
    const auto t = kui::theme::palette();
    auto accent = t.acc;
    auto ink = t.fg;
    auto feedback = flashAction == 3 ? kui::theme::success : t.warn;
    cv.Box(0, 0, W, float(H), kui::theme::cardRadius, t.card);
    if (!kui::theme::minimal) {
        // Tint opaque pixels only so the layered window keeps its antialiased edge.
        float strength = .0036f * kui::theme::glowPercent;
        for (int y = 0; y < cv.h; ++y) {
            float dy = (y + .5f) / cv.h;
            float fade = strength * (1 - dy) * (1 - dy);
            for (int x = 0; x < cv.w; ++x) {
                auto& p = cv.px[y * cv.w + x];
                float dx = (x + .5f) / cv.w;
                if ((p >> 24) == 255)
                    p = kui::Mix(p, kui::theme::cover, fade * (1 - .82f * dx));
            }
        }
    }
    appearance::fadeBackground(cv.px, std::size_t(cv.w) * cv.h, kui::theme::transparency);
    cv.Ring(0, 0, W, float(H), kui::theme::cardRadius, 1, kui::Fade(ink, .11f));
    cv.Box(18, 16, 56, 56, 11, t.well);
    if (g_snap.artSize) {
        int n = cv.P(56);
        const auto& tile = cardArt.get(n, cv.P(11));
        for (int j = 0; j < n; j++)
            for (int i = 0; i < n; i++) {
                auto v = tile[j * n + i];
                if (cv.px && j + cv.P(16) < cv.h && i + cv.P(18) < cv.w && (v >> 24))
                    cv.px[(j + cv.P(16)) * cv.w + i + cv.P(18)] = v;
            }
    } else
        cv.Icon("headset", 34, 32, 24, accent);
    cv.Text(g_snap.title.empty() ? L"MusicBar" : g_snap.title, 88, 20, 260, 24, 17, 600, ink, kui::Left,
            kui::Body);
    auto sub = g_snap.artist.empty() ? g_snap.album : g_snap.artist;
    cv.Text(sub.empty() ? ui18::NoActiveTrack() : sub, 88, 45, 260, 21, 13, 400, t.sub);
    auto gear = hot == Settings ? accent : t.sub;
    cv.Ring(365, 33, 16, 16, 8, 2, gear);
    cv.Disc(373, 41, 3, gear);
    for (int j = 0; j < 8; j++) {
        float angle = j * .78539816f, c = std::cos(angle), s = std::sin(angle);
        cv.Line(373 + 7 * c, 41 + 7 * s, 373 + 10 * c, 41 + 10 * s, 2.4f, gear);
    }
    cv.Icon("power", 405, 31, 20, hot == Power || focus == Power ? t.badF : t.sub);
    auto slider = [&](int id, float amount) {
        auto a = drawBounds(id, library);
        float x = a.x + 6, y = a.y + a.h * .5f, w = a.w - 12;
        float v = std::clamp(amount, 0.f, 1.f);
        cv.Box(x, y - 2, w, 4, 2, t.track);
        if (v > 0)
            cv.Box(x, y - 2, w * v, 4, 2, accent);
        if (enabled(id))
            cv.Disc(x + w * v, y, hot == id || pressed == id ? 6.f : 4.f, accent);
    };
    float position = pressed == Seek     ? preview
                     : timeline.duration ? float(timeline.position) / timeline.duration
                                         : 0;
    slider(Seek, position);
    auto elapsed =
        timeline.duration
            ? player::clockText(pressed == Seek ? static_cast<long long>(double(position) * timeline.duration)
                                                : timeline.position)
            : L"–:––";
    cv.Text(elapsed, 18, 96, 98, 20, 12, 400, t.sub, kui::Left, kui::Studio);
    cv.Text(timeline.duration ? player::clockText(timeline.duration) : L"–:––", 332, 96, 98, 20, 12, 400,
            t.sub, kui::Right, kui::Studio);
    int pending = library ? musicbar::pendingAction() : 0;
    if (library) {
        if (previewQueue()) {
            const auto& titles = musicbar::upcomingTitles();
            cv.Box(18, 122, 412, 141, 12, t.well);
            if (titles.empty())
                cv.Text(musicbar::upcomingStatus(), 28, 122, 392, 141, 14, 400, t.sub, kui::Center);
            if (titles.size() == 1) {
                cv.Text(ui18::UpNext(), 34, 160, 380, 22, 13, 500, accent, kui::Center);
                cv.Text(titles.front(), 34, 184, 380, 32, 16, 600, ink, kui::Center);
            } else
                for (unsigned n = 0; n < titles.size() && n < 5; ++n) {
                    float y = 125.f + 27.f * n;
                    cv.Text(std::to_wstring(n + 1), 26, y, 25, 27, 13, 500, accent, kui::Center);
                    cv.Text(titles[n], 58, y, 360, 27, 14, 400, ink, kui::Left);
                }
        } else {
            const wchar_t* labels[] = {ui18::Like(), ui18::Duration7Days(), ui18::AddToPlaylist()};
            const char* symbols[] = {"heart", "moon", "check"};
            for (int i = Like; i <= Add; i++) {
                auto a = drawBounds(i, library);
                bool active = (i == Like && musicbar::rating() == 1) || (i == Add && saved);
                auto color = active ? accent : enabled(i) ? ink : t.off;
                float alpha = active ? .16f : .055f;
                bool wait = pending == i - Like + 1;
                if (wait && motionEnabled)
                    alpha = .19f + .10f * float(std::sin(double(now) * .009));
                cv.Box(a.x, a.y, a.w, a.h, 12, kui::Fade(active || wait ? accent : ink, alpha));
                if (flashAction == i - Like + 1 && Flash() > 0)
                    cv.Box(a.x, a.y, a.w, a.h, 12, kui::Fade(feedback, float(Flash() * .36)));
                const float cx = a.x + a.w / 2.f;
                if (i == Add && !saved) {
                    cv.Line(cx - 7, a.y + 20, cx + 7, a.y + 20, 2, color);
                    cv.Line(cx, a.y + 13, cx, a.y + 27, 2, color);
                } else
                    cv.Icon(symbols[i - Like], cx - 10, a.y + 10, 20, color);
                cv.Text(i == Add && saved ? ui18::Added() : labels[i - Like], a.x, a.y + 33, a.w, 23, 13, 400,
                        color, kui::Center);
            }
            cv.Text(ui18::MyVibe(), 18, 195, 412, 22, 13, 400, t.sub);
            cv.Box(18, 223, 412, 40, 12, t.well);
            const wchar_t* modes[] = {ui18::Default(), ui18::Discover(), ui18::ByTrack()};
            for (int i = Normal; i <= Track; i++) {
                auto a = drawBounds(i, library);
                bool selected = musicbar::lastWave() == i - Normal + 1;
                if (selected || (pending == 4 && i == Track))
                    cv.Box(a.x, a.y, a.w, a.h, 9, kui::Fade(accent, .16f));
                cv.Text(modes[i - Normal], a.x, a.y, a.w, a.h, 13, 400,
                        !enabled(i) ? t.off
                        : selected  ? accent
                                    : t.fg,
                        kui::Center);
            }
        }
        for (int id : {PlayList, Upcoming}) {
            auto a = drawBounds(id, true);
            bool active = id == Upcoming && previewQueue();
            cv.Box(a.x, a.y, a.w, a.h, 10, active ? kui::Fade(accent, .16f) : t.well);
            auto color = active ? accent : ink;
            cv.Icon(id == PlayList ? "playlist" : active ? "bar" : "next", a.x + 12, a.y + 11, 17, color);
            cv.Text(id == PlayList ? ui18::RemotePlayList()
                    : active       ? ui18::BackToPlayer()
                                   : ui18::UpNext(),
                    a.x + 36, a.y, a.w - 42, a.h, 13, 500, color, kui::Center);
        }
    } else {
        for (int i = Back; i <= Forward; ++i) {
            auto a = drawBounds(i, false);
            float cx = a.x + a.w / 2.f, cy = a.y + a.h / 2.f;
            auto color = enabled(i) ? ink : t.off;
            if (i == Toggle) {
                cv.Disc(cx, cy, 21, enabled(i) ? accent : t.off);
                color = t.win;
                if (g_snap.playing) {
                    for (int d : {-4, 4})
                        cv.Line(cx + d, cy - 7, cx + d, cy + 7, 3, color);
                    continue;
                }
                // Optical center of the outlined triangle lies left of its bounding-box center.
                cx += 2.f;
            }
            float dir = i == Back ? -1.f : 1.f;
            if (i != Toggle)
                cv.Line(cx + dir * 8, cy - 7, cx + dir * 8, cy + 7, 2, color);
            cv.Line(cx - dir * 5, cy - 7, cx - dir * 5, cy + 7, 2, color);
            for (int d : {-7, 7})
                cv.Line(cx - dir * 5, cy + d, cx + dir * 5, cy, 2, color);
        }
    }
    const float row = drawBounds(Volume, library).y;
    cv.Line(18, row - 8, W - 18, row - 8, 1, t.line);
    cv.Icon(g_volMuted ? "volumeoff" : "volume", 20, row + 8, 20, enabled(Mute) ? ink : t.off);
    slider(Volume, g_volMuted ? 0.f : g_volPct * .01f);
    cv.Text(enabled(Volume) ? std::to_wstring(g_volMuted ? 0 : g_volPct) + L"%" : L"—", 372, row, 56, 36, 14,
            400, ink, kui::Right, kui::Studio);
    for (int i = 1; i <= Volume; ++i) {
        auto a = drawBounds(i, library);
        if (!shown(i, library) || (i >= Like && i <= Track && previewQueue()))
            continue;
        if ((hot == i || pressed == i) && i != Volume && i != Seek)
            cv.Box(a.x, a.y, a.w, a.h, 10, kui::Fade(i == Power ? t.badF : ink, pressed == i ? .15f : .07f));
        if (focus == i)
            cv.Ring(a.x, a.y, a.w, a.h, 10, 1, accent);
    }
    // Temporary hints share the space between the two time labels.
    int target = hot != None ? hot : focus;
    if (!notification.empty() && !previewQueue()) {
        if (library)
            cv.Box(14, 193, 420, 27, 8, t.card);
        cv.Text(notification, library ? 20.f : 106.f, library ? 193.f : 96.f, library ? 408.f : 236.f,
                library ? 27.f : 20.f, 13, 400, flashAction && now - flashStart < 3200 ? feedback : ink,
                kui::Center);
    } else {
        const wchar_t* hint = target == Power      ? ui18::ExitMusicbar()
                              : target == Settings ? ui18::Settings()
                              : target == Snooze   ? ui18::RightClickToChooseDuration()
                              : target == Seek     ? ui18::Seek()
                              : pending == 4       ? ui18::FindingTrack()
                                                   : L"";
        if (*hint)
            cv.Text(hint, 112, 96, 224, 20, 12, 400, t.sub, kui::Center);
    }
    SIZE sz{cv.w, cv.h};
    POINT src{};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (UpdateLayeredWindow(window, nullptr, nullptr, &sz, cv.dc, &src, 0, &bf, ULW_ALPHA)) {
        previous = state;
        uploaded = true;
    }
}

void adjust(int id, float x, bool commit) {
    auto a = bounds(id, library);
    preview = std::clamp((x - a.x - 6) / (a.w - 12), 0.f, 1.f);
    if (id == Volume && !g_volKey.empty()) {
        int pct = int(preview * 100 + .5f);
        if (g_volMuted && pct)
            app_volume::SetMute(g_volKey, false);
        if (g_volPct != pct) {
            app_volume::SetVolume(g_volKey, app_volume::ToScalar(pct));
            g_volPct = g_volPending = pct;
            g_volPendingUntil = GetTickCount64() + 1200;
        }
    } else if (id == Seek && commit && seeking == g_snap.title && seekArtist == g_snap.artist &&
               seekAlbum == g_snap.album) {
        media_session::Seek(preview, g_snap);
        timeline = media_session::Progress();
        poll = GetTickCount64() + 150;
    }
}

void close() {
    if (window)
        DestroyWindow(window);
}

void activate(int id) {
    if (!enabled(id))
        return;
    switch (id) {
    case Back:
        media_session::Send(media_session::Command::Previous);
        break;
    case Toggle:
        if (g_snap.active)
            media_session::Send(media_session::Command::PlayPause);
        else
            musicbar::playIdle();
        break;
    case Forward:
        media_session::Send(media_session::Command::Next);
        break;
    case Power:
        close();
        musicbar::exitApp();
        break;
    case Settings:
        close();
        musicbar::settings();
        break;
    case Like:
        musicbar::rateTrack(false);
        break;
    case Snooze:
        musicbar::snooze();
        break;
    case Add:
        musicbar::addTrack();
        break;
    case PlayList:
        close();
        musicbar::pickPlaybackPlaylist();
        break;
    case Upcoming:
        if (previewQueue())
            musicbar::clearUpcoming();
        else
            musicbar::requestUpcoming();
        break;
    case Mute:
        app_volume::SetMute(g_volKey, !g_volMuted);
        break;
    case Normal:
    case Discover:
    case Track:
        musicbar::wave(id - Normal + 1);
        break;
    }
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE && h == window)
            close();
        return 0;
    case WM_DESTROY:
        cardArt = {};
        kui::Trim();
        musicbar::clearUpcoming();
        KillTimer(h, 1);
        window = nullptr;
        pressed = hot = focus = None;
        return 0;
    case WM_TIMER:
        draw(true);
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE)
            close();
        else if (wp == VK_TAB) {
            if (sourceId != g_snap.appId || library != fullCard()) {
                close();
                return 0;
            }
            do {
                focus = (focus % Volume) + 1;
            } while (!enabled(focus));
            draw();
        } else if (wp == VK_RETURN || wp == VK_SPACE)
            activate(focus);
        else if ((wp == VK_LEFT || wp == VK_RIGHT) && (focus == Seek || focus == Volume) && enabled(focus)) {
            float v = focus == Seek ? float(timeline.position) / timeline.duration : g_volPct * .01f;
            startSeek();
            auto a = bounds(focus, library);
            adjust(focus, a.x + 6 + (v + (wp == VK_LEFT ? -.05f : .05f)) * (a.w - 12), true);
        }
        return 0;
    case WM_RBUTTONUP:
        if (library && hit(GET_X_LPARAM(lp) / scale, GET_Y_LPARAM(lp) / scale) == Snooze) {
            close();
            musicbar::menuRequest(true);
        }
        return 0;
    case WM_MOUSELEAVE:
        hot = None;
        draw();
        return 0;
    case WM_CAPTURECHANGED:
        pressed = None;
        return 0;
    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: {
        float x = GET_X_LPARAM(lp) / scale, y = GET_Y_LPARAM(lp) / scale;
        hot = hit(x, y);
        if (m == WM_LBUTTONDOWN) {
            pressed = hot;
            focus = None;
            startSeek();
            SetCapture(h);
        }
        if (m == WM_MOUSEMOVE) {
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
            TrackMouseEvent(&t);
        }
        if (pressed == Volume || pressed == Seek)
            adjust(pressed, x, m == WM_LBUTTONUP);
        if (m == WM_LBUTTONUP) {
            int id = pressed;
            pressed = None;
            ReleaseCapture();
            if (hot == id)
                activate(id);
        }
        draw();
        return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}

void toggle(HWND strip) {
    if (window) {
        close();
        return;
    }
    volume_popup::Close();
    sourceId = g_snap.appId;
    library = fullCard();
    H = library ? 382 : 240;
    RECT anchor{};
    if (!GetWindowRect(strip, &anchor))
        return;
    auto mon = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(mon, &mi))
        return;
    scale = MonitorDpi(mon) / 96.f;
    RECT r = mi.rcWork;
    scale = std::min({scale, (r.right - r.left) / float(W), (r.bottom - r.top) / float(H)});
    if (scale <= 0)
        return;
    int w = int(W * scale + .5f), h = int(H * scale + .5f);
    const auto pos = strip_place::CardRect({r.left, r.top, r.right, r.bottom},
                                           {anchor.left, anchor.top, anchor.right, anchor.bottom}, w, h,
                                           int(8 * scale + .5f));
    int x = pos.left, y = pos.top;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.hInstance = g_inst;
    wc.lpfnWndProc = proc;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wc.lpszClassName = L"MusicBarFlyout";
    static ATOM atom = RegisterClassExW(&wc);
    if (!atom)
        return;
    window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"MusicBar",
                             WS_POPUP, x, y, w, h, nullptr, nullptr, g_inst, nullptr);
    if (!window)
        return;
    poll = 0;
    draw();
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    SetTimer(window, 1, 100, nullptr);
}
}
