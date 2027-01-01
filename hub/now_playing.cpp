// Adapted for MusicBar, 2026-12-27. See README.md#credits.
#include "../resource_ids.h"
#include "now_playing.h"
#include "../config_path.h"
#include "bridge.h"
#include "../controls_model.h"
#include "../core.h"
#include "../player_model.h"
#include "ui_theme.h"
#include "text_mask.h"
#include <memory>
#include <span>
#include <tuple>
#include <utility>
#include <dwmapi.h>

#include "app_volume.h"
#include "i18n.h"
#include "media_session.h"
#include "strip_place.h"
#include "volume_popup.h"
#include "widget.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {

constexpr UINT WM_MEDIA = WM_MB_MEDIA;   // from media_session: the snapshot changed
constexpr UINT WM_APPVOL = WM_MB_VOLUME; // from app_volume: an app's volume or the list of apps changed
constexpr UINT WM_REPLACE =
    WM_MB_REPLACE; // after a drop: re-create and place the strips (not from inside a strip's own messages)
constexpr UINT_PTR kTrackGapTimer = 3;
player::TrackGap trackGap;
constexpr UINT_PTR kTimer = 1; // follows the taskbars, monitors and Explorer restarts, every second
const wchar_t* kClass = L"MusicBarNowPlaying";
const wchar_t* kKey = L"Software\\MusicBar";

// ---- settings ("Now Playing position") -------------------------------------------------------------------------

// Where the strip goes. The taskbar spots are strip_place::Spot in the same order. kDragged: where it was dropped
// on a taskbar with the mouse (NowPlayingAlong), the nearest spot there that fits.
// Keep persisted mode numbers stable. The retired mode used zero.
enum Mode { kFarLeft = 1, kAfterApps, kCentre, kFloat, kDragged, kModes };

struct Settings {
    bool loaded = false;
    int mode = kAfterApps; // NowPlayingSpot
    std::wstring monitor =
        L"main"; // NowPlayingMonitor: "main", "all" or one other monitor's id (widget::OtherMonitors)
    std::wstring
        floatMonitor; // NowPlayingFloat: monitor id, then where in its work area (strip_place::FloatRect)
    int fx = 10000, fy = 10000; // bottom-right corner until moved
    bool locked = false;        // NowPlayingLocked: the strip can't be dragged
    int along = -1;             // NowPlayingAlong: kDragged's spot (strip_place::AlongFraction), -1 = none
} g_set;

std::wstring ReadString(const wchar_t* name) {
    wchar_t buf[512] = {};
    if (mb::config::portable) {
        GetPrivateProfileStringW(L"Position", name, L"", buf, 512, mb::config::file.c_str());
        return buf;
    }
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
        return L"";
    return buf;
}

void WriteString(const wchar_t* name, const std::wstring& v) {
    if (mb::config::portable) {
        WritePrivateProfileStringW(L"Position", name, v.c_str(), mb::config::file.c_str());
        return;
    }
    RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, REG_SZ, v.c_str(),
                    (DWORD)((v.size() + 1) * sizeof(wchar_t)));
}

int ReadDword(const wchar_t* name, int fallback) {
    if (mb::config::portable)
        return int(GetPrivateProfileIntW(L"Position", name, fallback, mb::config::file.c_str()));
    DWORD v = 0, size = sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER, kKey, name, RRF_RT_REG_DWORD, nullptr, &v, &size) == ERROR_SUCCESS
               ? (int)v
               : fallback;
}

void WriteDword(const wchar_t* name, int v) {
    if (mb::config::portable) {
        WriteString(name, std::to_wstring(v));
        return;
    }
    DWORD d = (DWORD)v;
    RegSetKeyValueW(HKEY_CURRENT_USER, kKey, name, REG_DWORD, &d, sizeof(d));
}

void LoadSettings() {
    if (g_set.loaded)
        return;
    g_set.loaded = true;
    g_set.mode = ReadDword(L"NowPlayingSpot", kAfterApps);
    if (g_set.mode < kFarLeft || g_set.mode >= kModes)
        g_set.mode = kAfterApps;
    std::wstring m = ReadString(L"NowPlayingMonitor");
    if (!m.empty())
        g_set.monitor = m;
    g_set.locked = ReadDword(L"NowPlayingLocked", 0) != 0;
    g_set.along = std::min(ReadDword(L"NowPlayingAlong", -1), 10000);
    if (g_set.mode == kDragged && g_set.along < 0)
        g_set.mode = kAfterApps;
    // "fx,fy,monitor id" (the id has no commas in it, but take the rest of the line anyway)
    std::wstring f = ReadString(L"NowPlayingFloat");
    size_t a = f.find(L','), b = a == std::wstring::npos ? a : f.find(L',', a + 1);
    if (b != std::wstring::npos) {
        g_set.fx = std::clamp(_wtoi(f.substr(0, a).c_str()), 0, 10000);
        g_set.fy = std::clamp(_wtoi(f.substr(a + 1, b - a - 1).c_str()), 0, 10000);
        g_set.floatMonitor = f.substr(b + 1);
    }
}

void SaveFloat() {
    WriteString(L"NowPlayingFloat",
                std::to_wstring(g_set.fx) + L"," + std::to_wstring(g_set.fy) + L"," + g_set.floatMonitor);
}

HINSTANCE g_inst;
HWND g_sink; // message-only window: media notices and the timer
bool g_enabled;
media_session::Snapshot g_snap;
ULONGLONG songStart = 0;
bool motionEnabled = true;

struct Rgb {
    int r, g, b;
};

HFONT MakeFont(int px, int weight, const wchar_t* face, const wchar_t* fallback) {
    for (const wchar_t* f : {face, fallback}) {
        // Grayscale smoothing: the text is drawn as a coverage mask over the transparent taskbar.
        HFONT h = CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                              CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, f);
        HDC dc = CreateCompatibleDC(nullptr);
        HGDIOBJ o = SelectObject(dc, h);
        wchar_t got[LF_FACESIZE] = {};
        GetTextFaceW(dc, LF_FACESIZE, got);
        SelectObject(dc, o);
        DeleteDC(dc);
        if (!_wcsicmp(got, f) || f == fallback)
            return h;
        DeleteObject(h);
    }
    return nullptr;
}

// Coverage (0..1) of pixel (x, y) by a rounded rectangle, anti-aliased at the corners.
double Cover(int x, int y, int x0, int y0, int w, int h, int r) {
    if (x < x0 || y < y0 || x >= x0 + w || y >= y0 + h)
        return 0;
    double dx = x < x0 + r ? x0 + r - (x + 0.5) : (x >= x0 + w - r ? (x + 0.5) - (x0 + w - r) : 0);
    double dy = y < y0 + r ? y0 + r - (y + 0.5) : (y >= y0 + h - r ? (y + 0.5) - (y0 + h - r) : 0);
    if (dx <= 0 || dy <= 0)
        return 1;
    return std::min(1.0, std::max(0.0, r - std::sqrt(dx * dx + dy * dy) + 0.5));
}

// Premultiplied BGRA canvas over the transparent taskbar.
struct Canvas {
    int w, h;
    std::span<uint32_t> px;

    // Source-over of a premultiplied colour (b, g, r, a in 0..255).
    void Over(int x, int y, double b, double g, double r, double a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0)
            return;
        uint32_t& p = px[(size_t)y * w + x];
        double k = 1 - a / 255.0;
        int nb = (int)std::lround(b + (p & 0xFF) * k), ng = (int)std::lround(g + ((p >> 8) & 0xFF) * k);
        int nr = (int)std::lround(r + ((p >> 16) & 0xFF) * k), na = (int)std::lround(a + (p >> 24) * k);
        p = (uint32_t)std::min(na, 255) << 24 | (uint32_t)std::min(nr, 255) << 16 |
            (uint32_t)std::min(ng, 255) << 8 | (uint32_t)std::min(nb, 255);
    }

    void Blend(int x, int y, Rgb c, double a) { // a: 0..1
        a = std::min(a, 1.0) * 255;
        Over(x, y, c.b * a / 255, c.g * a / 255, c.r * a / 255, a);
    }

    void Round(int x0, int y0, int rw, int rh, int r, Rgb c, double a) {
        for (int y = y0; y < y0 + rh; y++)
            for (int x = x0; x < x0 + rw; x++)
                Blend(x, y, c, a * Cover(x, y, x0, y0, rw, rh, r));
    }
};

// The art (square, premultiplied BGRA) scaled down by area averaging into a rounded square.
void DrawArt(Canvas& cv, const media_session::Snapshot& s, int x0, int y0, int size, int radius) {
    const int n = s.artSize;
    for (int y = 0; y < size; y++) {
        double sy0 = (double)y * n / size, sy1 = (double)(y + 1) * n / size;
        for (int x = 0; x < size; x++) {
            double sx0 = (double)x * n / size, sx1 = (double)(x + 1) * n / size;
            double acc[4] = {}, wsum = 0;
            for (int yy = (int)sy0; yy < (int)std::ceil(sy1) && yy < n; yy++) {
                double wy = std::min(sy1, yy + 1.0) - std::max(sy0, (double)yy);
                for (int xx = (int)sx0; xx < (int)std::ceil(sx1) && xx < n; xx++) {
                    double wgt = wy * (std::min(sx1, xx + 1.0) - std::max(sx0, (double)xx));
                    uint32_t p = s.art.pixels()[(size_t)yy * n + xx];
                    acc[0] += wgt * (p & 0xFF);
                    acc[1] += wgt * ((p >> 8) & 0xFF);
                    acc[2] += wgt * ((p >> 16) & 0xFF);
                    acc[3] += wgt * (p >> 24);
                    wsum += wgt;
                }
            }
            if (wsum <= 0)
                continue;
            double k = Cover(x0 + x, y0 + y, x0, y0, size, size, radius) / wsum;
            cv.Over(x0 + x, y0 + y, acc[0] * k, acc[1] * k, acc[2] * k, acc[3] * k);
        }
    }
}

// Text in `c`, laid out by DrawTextW in rectangle `r`: drawn white on black as a coverage mask, then blended.
// One top-down surface per strip. The window manager reads it synchronously.
struct StripSurface {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    Canvas frame{};

    StripSurface(int w, int h) {
        dc = CreateCompatibleDC(nullptr);
        if (!dc)
            return;
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
        void* bits = nullptr;
        bitmap = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap || !bits)
            return;
        previous = SelectObject(dc, bitmap);
        if (!previous)
            return;
        frame = {w, h, std::span<uint32_t>(static_cast<uint32_t*>(bits), size_t(w) * h)};
    }

    StripSurface(const StripSurface&) = delete;
    StripSurface& operator=(const StripSurface&) = delete;

    ~StripSurface() {
        if (previous)
            SelectObject(dc, previous);
        if (bitmap)
            DeleteObject(bitmap);
        if (dc)
            DeleteDC(dc);
    }
};

// UI thread only. Reuse the largest mask needed by the current strips.
std::unique_ptr<StripSurface> textMask;

void Text(Canvas& cv, const std::wstring& s, HFONT f, Rgb c, RECT r, UINT flags, double elapsed = -1,
          double scale = 1, bool* marquee = nullptr) {
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || s.empty())
        return;
    if (!f)
        return;
    if (!textMask || textMask->frame.w < w * 2 || textMask->frame.h < h * 2) {
        auto next = std::make_unique<StripSurface>(std::max(w * 2, textMask ? textMask->frame.w : 0),
                                                   std::max(h * 2, textMask ? textMask->frame.h : 0));
        if (next->frame.px.empty())
            return;
        textMask = std::move(next);
    }
    HDC dc = textMask->dc;
    auto* bits = textMask->frame.px.data();
    const int stride = textMask->frame.w;
    const XFORM transform{2, 0, 0, 2, 0, 0};
    const int factor = SetGraphicsMode(dc, GM_ADVANCED) && SetWorldTransform(dc, &transform) ? 2 : 1;
    HGDIOBJ of = SelectObject(dc, f);
    if (!of)
        return;
    for (int row = 0; row < h * factor; ++row)
        std::fill_n(bits + size_t(row) * stride, w * factor, 0u);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT local{0, 0, w, h};
    int overflow = 0, shift = 0;
    if (elapsed >= 0) {
        SIZE size{};
        GetTextExtentPoint32W(dc, s.data(), int(s.size()), &size);
        overflow = std::max(0, int(size.cx) - w);
        if (marquee && overflow > 0)
            *marquee = true;
        shift = player::scroll(overflow, elapsed, scale);
        local.left = -shift;
        local.right = w + overflow - shift;
    }
    DrawTextW(dc, s.c_str(), (int)s.size(), &local,
              flags | DT_SINGLELINE | DT_NOPREFIX | (elapsed < 0 ? DT_END_ELLIPSIS : 0));
    GdiFlush();
    const auto* p = bits;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const auto* pixel = p + ((size_t)y * stride + x) * factor;
            int cov = factor == 2 ? kui::coverage<2, 2>(pixel, stride) : kui::coverage<1, 1>(pixel, stride);
            double fade = 1;
            if (shift > 0)
                fade = std::min(fade, x / (9 * scale));
            if (overflow > shift)
                fade = std::min(fade, (w - 1 - x) / (9 * scale));
            if (cov)
                cv.Blend(r.left + x, r.top + y, c, fade * cov / 255.0);
        }
    SelectObject(dc, of);
}

int WindowDpi(HWND w) {
    UINT d = w ? GetDpiForWindow(w) : 0;
    return d ? (int)d : 96;
}

int MonitorDpi(HMONITOR mon) {
    using Fn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static Fn fn = [] {
        HMODULE shcore = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return shcore
                   ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(shcore, "GetDpiForMonitor")))
                   : nullptr;
    }();
    UINT x = 0, y = 0;
    return fn && SUCCEEDED(fn(mon, 0 /* MDT_EFFECTIVE_DPI */, &x, &y)) && x ? (int)x : 96;
}

// ---- the playing app's volume (speaker button, mouse wheel, tooltip) ---------------------------------------------
// The media source is matched to its app's audio sessions by process (app_volume::MatchMedia); without a match the
// speaker button is left out.
std::wstring g_volKey, g_volName; // the matched app (app_volume key, shown name); "" = none
int g_volPct = -1;                // its volume, 0..100
bool g_volMuted;
int g_volPending = -1; // set by the wheel, shown until Windows reports it back
ULONGLONG g_volPendingUntil;
int g_wheelRemainder;

std::wstring notification;
ULONGLONG noticeEnd = 0;

void MatchVolume() {
    app_volume::Snapshot v = app_volume::Get();
    int i = g_snap.active ? app_volume::MatchMedia(g_snap.appId, g_snap.app, v.apps) : -1;
    if (!musicbar::audioKey.empty() && g_snap.active) {
        i = -1;
        for (size_t j = 0; j < v.apps.size(); ++j)
            if (v.apps[j].key == musicbar::audioKey && !v.apps[j].system)
                i = int(j);
    } else if (i < 0 && g_snap.active && services::identify(g_snap.appId) == services::Provider::Yandex) {
        for (size_t j = 0; j < v.apps.size(); ++j)
            if (mb::musicName(v.apps[j].exeBase) || mb::musicName(v.apps[j].name)) {
                i = int(j);
                if (v.apps[j].active)
                    break;
            }
    }
    if (i < 0 || g_volKey != v.apps[(size_t)i].key)
        g_volPending = -1;
    g_volKey = i >= 0 ? v.apps[(size_t)i].key : L"";
    g_volName = i >= 0 ? v.apps[(size_t)i].name : L"";
    g_volPct = i >= 0 ? app_volume::ToPercent(v.apps[(size_t)i].volume) : -1;
    g_volMuted = i >= 0 && v.apps[(size_t)i].muted;
    if (g_volPending >= 0 && (GetTickCount64() > g_volPendingUntil || g_volPending == g_volPct))
        g_volPending = -1;
    if (g_volPending >= 0)
        g_volPct = g_volPending;
}

std::wstring VolumeTip() {
    std::wstring name = g_volName.empty() ? g_snap.app : g_volName;
    if (g_volMuted)
        return ui18::format(ui18::AppMuted(), {{L"app", name}});
    return ui18::format(ui18::AppVolumePercent(),
                        {{L"app", name}, {L"percent", std::to_wstring(std::max(0, g_volPct))}});
}

wchar_t VolumeGlyph() {
    return g_volMuted      ? 0xE74F
           : g_volPct <= 0 ? 0xE992
           : g_volPct < 34 ? 0xE993
           : g_volPct < 67 ? 0xE994
                           : 0xE995; // Mute, Volume0..3
}

// ---- layout ------------------------------------------------------------------------------------------------------
// The strip is a row of parts (a column on a left / right taskbar). Layout is kept apart from placement: Layout()
// sizes and arranges the parts for a shape, Place() / FloatTarget() decide where the whole strip goes.
//
// To add a control (e.g. a volume button): add a Part before kParts, give it a Spec in Layout(), draw it in
// Paint() and act on its click in Click(). Hit testing, hover and placement then pick it up on their own; parts
// that are buttons are listed in IsButton().
enum Part {
    kArt,
    kText,
    kPrev,
    kPlay,
    kNext,
    kLike,
    kDislike,
    kAdd,
    kVolume,
    kParts,
    kNone = -1
}; // kVolume: only while the playing app has sound

bool IsButton(int p) {
    return p == kPrev || p == kPlay || p == kNext || p == kLike || p == kDislike || p == kAdd || p == kVolume;
}

// A button the source offers (greyed out otherwise).
bool ButtonEnabled(int p) {
    if (!g_snap.active)
        return p == kPlay;
    if (p == kPlay && !g_snap.playing && !g_snap.canPlayPause && musicbar::canResumeLinked(g_snap.appId))
        return true;
    return p == kPrev   ? g_snap.canPrevious
           : p == kNext ? g_snap.canNext
           : p == kPlay ? g_snap.canPlayPause
                        : p == kVolume || p == kLike || p == kDislike || p == kAdd;
}

enum class Shape { Row, Column, Float }; // horizontal taskbar, left / right taskbar, floating window

struct Layout {
    Shape shape = Shape::Row;
    int dpi = 96;
    int w = 0, h = 0;
    bool message = false; // "Nothing playing"
    bool divider[kParts] = {};
    bool on[kParts] = {};
    RECT part[kParts] = {}; // strip pixels

    bool operator==(const Layout& o) const {
        for (int i = 0; i < kParts; ++i)
            if (on[i] != o.on[i] || divider[i] != o.divider[i])
                return false;
        return shape == o.shape && dpi == o.dpi && w == o.w && h == o.h && message == o.message &&
               on[kVolume] == o.on[kVolume];
    }
};

// `thickness`: the taskbar's height (Row) or width (Column); ignored for Float.
Layout MakeLayout(Shape shape, int dpi, int thickness, bool message, int compact = 0) {
    auto px = [dpi](int v) { return MulDiv(v, dpi, 96); };
    Layout L;
    L.shape = shape;
    L.dpi = dpi;
    L.message = message;
    const bool column = shape == Shape::Column, floating = shape == Shape::Float;
    const int across = floating ? px(56) : thickness;

    // Each part's size along the strip and across it, and the space before it. Parts are centred across.
    struct Spec {
        bool on;
        int along, across, before;
    } spec[kParts];

    const int art = std::clamp(across - px(10), px(16), px(28));
    spec[kArt] = {true, art, art, px(10)};
    spec[kText] = {!column, px(floating ? 160 : compact ? 94 : 125), across, px(8)};
    const int bAlong = px(compact ? 24 : column ? 28 : floating ? 32 : 26);
    const int bAcross = column ? across - px(8) : std::min(across - px(8), px(floating ? 36 : 32));
    const auto mask = musicbar::buttonMask() & (0x47u | musicbar::features(g_snap.appId).buttons());
    for (int b = kPrev; b <= kVolume; ++b) {
        bool on = controls::visible(mask, b - kPrev, message, compact);
        if (b == kVolume && g_volKey.empty())
            on = false;
        bool first = true;
        const int group = b < kLike ? kPrev : b < kVolume ? kLike : kVolume;
        for (int i = group; i < b; ++i)
            if (spec[i].on)
                first = false;
        L.divider[b] = on && first && !message;
        const int width = b == kVolume && !column && !compact ? px(58) : bAlong;
        spec[b] = {on, width, bAcross, first ? px(10) : 0};
    }
    const int trailing = px(10);
    int at = 0;
    for (int i = 0; i < kParts; i++) {
        if (!spec[i].on)
            continue;
        at += spec[i].before;
        int c = (across - spec[i].across) / 2;
        L.part[i] = column ? RECT{c, at, c + spec[i].across, at + spec[i].along}
                           : RECT{at, c, at + spec[i].along, c + spec[i].across};
        L.on[i] = true;
        at += spec[i].along;
    }
    at += trailing;
    L.w = column ? across : at;
    L.h = column ? at : across;
    return L;
}

// ---- strips ------------------------------------------------------------------------------------------------------
// One strip per taskbar it is shown on, or a single floating one.
struct StripFonts {
    int dpi = 0;
    HFONT icons{}, bigIcon{}, title{}, body{}, number{};

    ~StripFonts() {
        for (auto f : {icons, bigIcon, title, body, number})
            if (f)
                DeleteObject(f);
    }
};

struct Strip {
    std::unique_ptr<StripFonts> fonts;
    HWND bar = nullptr; // the taskbar it is a child of; null for the floating window
    HWND wnd = nullptr;
    Layout layout; // of the last paint, for hit testing
    bool painted = false;
    player::Hover hover[kParts]{};
    ULONGLONG hoverTick = 0;
    bool fading = false;
    int hot = kNone, pressed = kNone;
    bool marquee = false;
    std::unique_ptr<StripSurface> surface;
    std::vector<uint32_t> meterBase;
    int meterX = 0, meterY = 0;
    bool tracking = false;
    RECT
        placed{}; // where it was put (parent client coordinates for a taskbar strip, screen for the floating one)
    HWND tip = nullptr; // the speaker button's tooltip
};

std::vector<Strip> g_strips;

// Dragging a strip. The floating one moves itself; a taskbar strip is a child of its taskbar and can't leave it,
// so a floating copy (g_ghost) follows the mouse instead and the strip stays put until the drop.
bool g_armed, g_dragging;
POINT g_downAt, g_grab; // screen point pressed; cursor offset into the window
double g_grabFrac;      // where along the strip it was grabbed (0..1)
Strip g_ghost;          // the copy, while a taskbar strip is dragged

Strip* Find(HWND w) {
    for (auto& s : g_strips)
        if (s.wnd == w)
            return &s;
    return nullptr;
}

void Hide(Strip& s) {
    if (s.wnd && IsWindowVisible(s.wnd))
        ShowWindow(s.wnd, SW_HIDE);
    s.hot = s.pressed = kNone;
    for (auto& h : s.hover)
        h = {};
    s.fading = false;
    s.placed = RECT{};
}

Rgb ToRgb(kui::Col c) {
    return {int(c >> 16 & 255), int(c >> 8 & 255), int(c & 255)};
}

// The tooltip over the speaker button with the level: made with the strip, follows the button and the level.
void UpdateTip(Strip& s) {
    if (&s == &g_ghost)
        return;
    const bool on = s.layout.on[kVolume];
    if (!s.tip && !on)
        return;
    if (!s.tip) {
        s.tip = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TRANSPARENT, TOOLTIPS_CLASSW, nullptr,
                                WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, nullptr, nullptr, g_inst,
                                nullptr);
        if (!s.tip)
            return;
        TTTOOLINFOW ti{sizeof(ti)};
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = s.wnd;
        ti.uId = 1;
        ti.lpszText = const_cast<wchar_t*>(L"");
        SendMessageW(s.tip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
    std::wstring text = on ? VolumeTip() : L"";
    TTTOOLINFOW ti{sizeof(ti)};
    ti.hwnd = s.wnd;
    ti.uId = 1;
    ti.rect = on ? s.layout.part[kVolume] : RECT{};
    SendMessageW(s.tip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
    ti.lpszText = const_cast<wchar_t*>(text.c_str());
    SendMessageW(s.tip, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
}

void DestroyStrip(Strip& s) {
    if (s.tip) {
        DestroyWindow(s.tip);
        s.tip = nullptr;
    }
    if (s.wnd && IsWindow(s.wnd))
        DestroyWindow(s.wnd);
}

// Draws the strip's layout into its layered window (size only; Move() places it).
int flashAction = 0;
ULONGLONG flashStart = 0;

double Flash() {
    auto elapsed = GetTickCount64() - flashStart;
    return motionEnabled && flashAction && elapsed < 950 ? std::sin(3.14159265 * elapsed / 950.) : 0;
}

Rgb Tint() {
    return ToRgb(kui::theme::palette().acc);
}

// Layered windows use only premultiplied ARGB; no DWM backdrop.
struct ArtTile {
    unsigned version = 0;
    int width = 0, rounding = 0;
    std::vector<uint32_t> pixels;

    const std::vector<uint32_t>& get(int size, int radius) {
        if (version != g_snap.artVersion || width != size || rounding != radius) {
            pixels.assign(size_t(size) * size, 0);
            Canvas tile{size, size, pixels};
            DrawArt(tile, g_snap, 0, 0, size, radius);
            version = g_snap.artVersion;
            width = size;
            rounding = radius;
        }
        return pixels;
    }
};

ArtTile cardArt;

void CachedArt(Canvas& cv, RECT r, int size, int radius) {
    static ArtTile stripArt;
    const auto& pixels = stripArt.get(size, radius);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) {
            auto v = pixels[y * size + x];
            cv.Over(r.left + x, r.top + y, v & 255, (v >> 8) & 255, (v >> 16) & 255, v >> 24);
        }
}

void Upload(Strip& s) {
    SIZE sz{s.layout.w, s.layout.h};
    POINT src{};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    s.painted =
        UpdateLayeredWindow(s.wnd, nullptr, nullptr, &sz, s.surface->dc, &src, 0, &bf, ULW_ALPHA) != FALSE;
}

// Save only the area touched by the three bars, including DPI rounding.
void MeterBackground(Strip& s, bool save) {
    auto& cv = s.surface->frame;
    auto px = [&](int v) { return MulDiv(v, s.layout.dpi, 96); };
    int left = std::max(0, s.meterX), right = std::min(cv.w, s.meterX + px(8) + px(2));
    int top = std::max(0, s.meterY - px(12)), bottom = std::min(cv.h, s.meterY);
    if (right <= left || bottom <= top) {
        s.meterBase.clear();
        return;
    }
    int width = right - left;
    if (save)
        s.meterBase.resize(size_t(width) * (bottom - top));
    for (int y = top; y < bottom; ++y) {
        auto* frame = cv.px.data() + size_t(y) * cv.w + left;
        auto* base = s.meterBase.data() + size_t(y - top) * width;
        if (save)
            std::copy_n(frame, width, base);
        else
            std::copy_n(base, width, frame);
    }
}

void Meter(Canvas& cv, const Strip& s) {
    auto px = [&](int v) { return MulDiv(v, s.layout.dpi, 96); };
    for (int j = 0; j < 3; ++j) {
        double phase = GetTickCount64() * .005 + j * 2.;
        int height = px(g_snap.playing && motionEnabled ? int(8 + 3.5 * std::sin(phase) + .5) : 6);
        cv.Round(s.meterX + px(j * 4), s.meterY - height, px(2), height, px(1), Tint(), 1);
    }
}

bool framesRunning = false;

void RequestFrames() {
    if (!framesRunning && g_enabled && g_sink)
        framesRunning = SetTimer(g_sink, 2, kui::theme::frameMs, nullptr) != 0;
}

void Paint(Strip&, const Layout&);

void Animate(Strip& s) {
    // Reuse the text, art, icons and glass while only the equalizer moves.
    if (!s.meterBase.empty() && !s.tracking && g_snap.playing && !musicbar::pendingAction() && !Flash() &&
        notification.empty()) {
        MeterBackground(s, false);
        Meter(s.surface->frame, s);
        Upload(s);
    } else
        Paint(s, s.layout);
}

void Paint(Strip& s, const Layout& L) {
    const int W = L.w, H = L.h;
    auto px = [&](int v) { return MulDiv(v, L.dpi, 96); };
    const auto palette = kui::theme::palette();
    const Rgb fg = ToRgb(palette.fg), sub = ToRgb(palette.sub), off = ToRgb(palette.off);
    if (!s.surface || s.surface->frame.w != W || s.surface->frame.h != H) {
        auto next = std::make_unique<StripSurface>(W, H);
        if (next->frame.px.empty()) {
            s.painted = false;
            return;
        }
        s.surface = std::move(next);
    }
    auto& cv = s.surface->frame;
    std::fill(cv.px.begin(), cv.px.end(), 0u);
    s.marquee = false;
    const bool vertical = L.shape == Shape::Column;
    const int inset = px(3), x = vertical ? inset : 0, y = vertical ? 0 : inset;
    const int w = W - 2 * x, h = H - 2 * y, round = std::min(w, h) / 2;
    const auto now = GetTickCount64();
    const auto tint = ToRgb(palette.acc);
    const float dt = s.hoverTick ? float(now - s.hoverTick) : 0.f;
    s.hoverTick = now;
    s.fading = false;
    for (int i = kPrev; i <= kVolume; ++i)
        s.fading |= s.hover[i].step(L.on[i] && s.hot == i && ButtonEnabled(i), dt, motionEnabled);
    const double glow = kui::theme::minimal ? 0. : kui::theme::glowPercent * .01;
    const auto feedback =
        kui::theme::minimal ? tint : ToRgb(flashAction == 3 ? kui::theme::success : palette.warn);
    const int pending = musicbar::pendingAction();
    cv.Round(x, y, w, h, round, {255, 255, 255}, .08);
    auto bg = ToRgb(palette.card);
    cv.Round(x + 1, y + 1, w - 2, h - 2, round - 1, bg, s.bar ? .88 : .95);
    cv.Round(x + 1, y + 1, w - 2, h - 2, round - 1, tint, .09 * glow);
    // Diffuse the artwork colour at the leading end, clipped to the glass.
    const int extent = std::min(px(280), vertical ? h : w);
    for (int i = 1; glow > 0 && i < extent; ++i) {
        double u = 1. - double(i) / extent;
        for (int j = 1; j < (vertical ? w : h) - 1; ++j) {
            int ax = x + (vertical ? j : i), ay = y + (vertical ? i : j);
            cv.Blend(ax, ay, tint, .40 * glow * u * u * Cover(ax, ay, x + 1, y + 1, w - 2, h - 2, round - 1));
        }
    }
    appearance::fadeBackground(cv.px.data(), cv.px.size(), kui::theme::transparency);
    if (Flash() > 0)
        cv.Round(x + 1, y + 1, w - 2, h - 2, round - 1, feedback, .27 * Flash());
    for (int i = kPrev; i <= kVolume; ++i)
        if (L.divider[i]) {
            auto a = L.part[i];
            if (vertical)
                cv.Round((W - px(16)) / 2, a.top - px(5), px(16), 1, 0, fg, .085);
            else
                cv.Round(a.left - px(5), (H - px(16)) / 2, 1, px(16), 0, fg, .085);
        }
    if (!s.fonts || s.fonts->dpi != L.dpi) {
        auto fresh = std::make_unique<StripFonts>();
        fresh->icons = MakeFont(px(14), FW_NORMAL, L"Segoe Fluent Icons", L"Segoe MDL2 Assets");
        fresh->bigIcon = MakeFont(px(18), FW_NORMAL, L"Segoe Fluent Icons", L"Segoe MDL2 Assets");
        fresh->title = MakeFont(px(12), FW_SEMIBOLD, L"Segoe UI Variable Text", L"Segoe UI");
        fresh->body = MakeFont(px(11), FW_NORMAL, L"Segoe UI Variable Text", L"Segoe UI");
        fresh->number = MakeFont(px(12), FW_NORMAL, kui::theme::typeface, L"Segoe UI");
        if (fresh->icons && fresh->bigIcon && fresh->title && fresh->body && fresh->number)
            fresh->dpi = L.dpi;
        s.fonts = std::move(fresh);
    }
    const auto& fonts = *s.fonts;
    HFONT icons = fonts.icons, bigIcon = fonts.bigIcon, title = fonts.title, body = fonts.body,
          number = fonts.number;
    const double plateA = .12;
    for (int i = 0; i < kParts; i++) {
        if (!L.on[i])
            continue;
        const RECT r = L.part[i];
        const int pw = r.right - r.left, ph = r.bottom - r.top;
        switch (i) {
        case kArt:
            if (!L.message && g_snap.artSize > 0) {
                CachedArt(cv, r, pw, px(6));
            } else {
                cv.Round(r.left, r.top, pw, ph, px(4), fg, plateA);
                Text(cv, std::wstring(1, (wchar_t)0xEC4F), L.message ? icons : bigIcon, sub, r,
                     DT_CENTER | DT_VCENTER); // MusicNote
            }
            break;
        case kText:
            if (L.message) {
                Text(cv, notification.empty() ? std::wstring(L"MusicBar") : notification, body, fg, r,
                     DT_LEFT | DT_VCENTER);
            } else {
                // title over artist (or the app when there is no artist), centred as a pair
                const int lineT = px(16), lineB = px(15);
                const int ty = r.top + (ph - lineT - lineB) / 2;
                std::wstring second = g_snap.artist.empty() ? g_snap.app : g_snap.artist;
                double elapsed = motionEnabled ? (now - songStart) / 1000. : -1.;
                if (!notification.empty()) {
                    cv.Round(r.left, ty, pw, lineT, px(6),
                             flashAction && now - flashStart < 3200 ? feedback : tint, .2);
                    Text(cv, notification, body, fg, {r.left + px(3), ty, r.right - px(3), ty + lineT},
                         DT_LEFT | DT_VCENTER);
                } else {
                    Text(cv, g_snap.title.empty() ? g_snap.app : g_snap.title, title, fg,
                         {r.left, ty, r.right - px(18), ty + lineT}, DT_LEFT | DT_TOP, elapsed, L.dpi / 96.,
                         &s.marquee);
                    s.meterX = r.right - px(11);
                    s.meterY = ty + px(13);
                }
                Text(cv, second, body, sub, {r.left, ty + lineT, r.right, ty + lineT + lineB},
                     DT_LEFT | DT_TOP, elapsed, L.dpi / 96., &s.marquee);
            }
            break;
        case kPrev:
        case kPlay:
        case kNext:
        case kLike:
        case kDislike:
        case kAdd:
        case kVolume: {
            // Previous, Pause / Play, Next, the playing app's volume
            const bool liked = i == kLike && musicbar::rating() == 1;
            const bool disliked = i == kDislike && musicbar::rating() == 2;
            const wchar_t glyph =
                i == kLike      ? (liked ? 0xEB52 : 0xEB51)
                : i == kDislike ? 0xE708
                : i == kAdd  ? (musicbar::marked(g_snap.title, g_snap.artist, g_snap.album) ? 0xE73E : 0xE710)
                : i == kPrev ? 0xE892
                : i == kNext ? 0xE893
                : i == kVolume ? VolumeGlyph()
                               : (wchar_t)(g_snap.playing ? 0xE769 : 0xE768);
            const bool on = ButtonEnabled(i);
            const bool down = on && s.pressed == i;
            const float hover = s.hover[i].opacity();
            if (on && (hover > 0 || down))
                cv.Round(r.left, r.top, pw, ph, std::min(px(kui::theme::controlRadius), std::min(pw, ph) / 2),
                         tint, down ? .26 : .15 * hover);
            int action = i == kLike ? 1 : i == kDislike ? 2 : i == kAdd ? 3 : 0;
            if (action && action == pending)
                cv.Round(r.left, r.top, pw, ph, px(9), tint,
                         motionEnabled ? .21 + .12 * std::sin(now * .008) : .21);
            RECT glyphBox = r;
            if (i == kVolume && !vertical && pw >= px(50)) {
                glyphBox.right = r.left + px(22);
                Text(cv, std::to_wstring(g_volMuted ? 0 : g_volPct) + L"%", number, sub,
                     {glyphBox.right, r.top, r.right, r.bottom}, DT_CENTER | DT_VCENTER);
            }
            auto ink = ToRgb(kui::Mix(palette.fg, palette.acc, hover));
            if (!on)
                ink = off;
            else if (down || liked || disliked)
                ink = tint;
            if (on && disliked && !kui::theme::minimal)
                ink = ToRgb(palette.warn);
            if (action && flashAction == action && Flash() > 0)
                ink = feedback;
            Text(cv, std::wstring(1, glyph), icons, ink, glyphBox, DT_CENTER | DT_VCENTER);
            break;
        }
        }
    }

    if (&L != &s.layout)
        s.layout = L;
    bool cache = !s.fading && !s.marquee && !s.tracking && g_snap.playing && L.on[kText] && !L.message &&
                 notification.empty() && !pending && Flash() == 0;
    if (cache)
        MeterBackground(s, true);
    else
        s.meterBase.clear();
    if (!L.message && L.on[kText] && notification.empty())
        Meter(cv, s);
    Upload(s);
    if (s.marquee || s.fading || (motionEnabled && (g_snap.playing || pending)) || Flash() > 0)
        RequestFrames();
    if (&L != &s.layout)
        UpdateTip(s);
}

// Puts the painted strip at (x, y) in its parent (the taskbar's client area, or the screen) and shows it.
void Move(Strip& s, int x, int y) {
    const int w = s.layout.w, h = s.layout.h;
    RECT want{x, y, x + w, y + h};
    // Above the taskbar's own content (sibling windows); the floating strip stays topmost.
    bool covered = s.bar && widget::CoveredByOthers(s.wnd);
    if (!covered && IsWindowVisible(s.wnd) && EqualRect(&want, &s.placed))
        return;
    SetWindowPos(s.wnd, s.bar ? HWND_TOP : HWND_TOPMOST, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    s.placed = want;
}

// ---- floating position -------------------------------------------------------------------------------------------

struct MonitorEntry {
    HMONITOR mon;
    std::wstring id;
};

std::vector<MonitorEntry> Monitors() {
    std::vector<MonitorEntry> out;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR m, HDC, LPRECT, LPARAM lp) -> BOOL {
            reinterpret_cast<std::vector<MonitorEntry>*>(lp)->push_back({m, widget::MonitorIdOf(m)});
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&out));
    return out;
}

// The monitor the floating strip was saved on, or the main one when that monitor is gone.
HMONITOR FloatMonitor() {
    if (!g_set.floatMonitor.empty()) {
        auto mons = Monitors();
        std::vector<std::wstring> ids;
        for (const auto& m : mons)
            ids.push_back(m.id);
        int i = widget::FindMonitor(ids, g_set.floatMonitor);
        if (i >= 0)
            return mons[i].mon;
    }
    return MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

strip_place::Rect WorkArea(HMONITOR mon) {
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    return {mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom};
}

int FloatMargin(int dpi) {
    return MulDiv(12, dpi, 96);
}

// Saves where the floating strip is now: its monitor and its place in that monitor's work area.
void SaveFloatPosition(const Strip& s) {
    RECT r{};
    if (!GetWindowRect(s.wnd, &r))
        return;
    HMONITOR mon = MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);
    strip_place::FloatFractions(WorkArea(mon), r.right - r.left, r.bottom - r.top, FloatMargin(s.layout.dpi),
                                r.left, r.top, g_set.fx, g_set.fy);
    g_set.floatMonitor = widget::MonitorIdOf(mon);
    SaveFloat();
}

// ---- placing -----------------------------------------------------------------------------------------------------

// Lays out, paints (when something changed or `repaint`) and places one strip, or hides it.
void Update(Strip& s, bool repaint) {
    if (!s.wnd || !IsWindow(s.wnd))
        return;
    const bool message = !g_snap.active;
    if (!s.bar) {
        if (g_dragging) { // the mouse places it; only redraw
            if (repaint || s.layout.message != message)
                Paint(s, MakeLayout(Shape::Float, s.layout.dpi, 0, message));
            return;
        }
        HMONITOR mon = FloatMonitor();
        Layout L = MakeLayout(Shape::Float, MonitorDpi(mon), 0, message);
        if (!s.painted || repaint || !(L == s.layout))
            Paint(s, L);
        if (!s.painted) {
            Hide(s);
            return;
        }
        strip_place::Rect r =
            strip_place::FloatRect(WorkArea(mon), L.w, L.h, FloatMargin(L.dpi), g_set.fx, g_set.fy);
        Move(s, r.left, r.top);
        return;
    }
    strip_place::Taskbar t;
    RECT client{};
    if (!widget::ReadTaskbar(s.bar, t) || !GetClientRect(s.bar, &client) || client.right <= 0 ||
        client.bottom <= 0) {
        Hide(s);
        return;
    }
    const int dpi = WindowDpi(s.bar);
    Layout L;
    strip_place::Rect r;
    bool placed = false;
    for (int compact = 0; compact <= 2 && !placed; compact++) {
        L = MakeLayout(t.vertical ? Shape::Column : Shape::Row, dpi,
                       t.vertical ? client.right : client.bottom, message, compact);
        int length = t.vertical ? L.h : L.w, thickness = t.vertical ? L.w : L.h, gap = MulDiv(4, dpi, 96);
        placed = g_set.mode == kDragged && g_set.along >= 0
                     ? strip_place::PlaceNear(t, strip_place::AlongCentre(t, g_set.along), length, thickness,
                                              gap, r)
                     : strip_place::Place(t, (strip_place::Spot)std::min(g_set.mode, (int)kCentre), length,
                                          thickness, gap, r);
    }
    if (!placed) {
        Hide(s); // no room at the chosen spot: never cover a task button or another widget
        return;
    }
    if (!s.painted || repaint || !(L == s.layout))
        Paint(s, L);
    if (!s.painted) {
        Hide(s);
        return;
    }
    // In a right-to-left taskbar client x runs from the right edge, so the strip's screen right edge is its client left.
    POINT p{t.rtl ? r.right : r.left, r.top};
    ScreenToClient(s.bar, &p);
    Move(s, p.x, p.y);
}

// The taskbars that should show the strip ({ nullptr } = the floating window).
std::vector<HWND> WantedBars() {
    if (g_set.mode == kFloat)
        return {nullptr};
    std::vector<HWND> out;
    HWND main = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (g_set.monitor == L"all") {
        if (main)
            out.push_back(main);
        for (HWND b : widget::OtherTaskbars())
            out.push_back(b);
        return out;
    }
    if (g_set.monitor != L"main") {
        std::vector<HWND> others = widget::OtherTaskbars();
        std::vector<std::wstring> ids;
        for (HWND b : others)
            ids.push_back(widget::TaskbarMonitorId(b));
        int i = widget::FindMonitor(ids, g_set.monitor);
        if (i >= 0)
            return {others[i]};
    }
    if (main)
        out.push_back(main); // the main taskbar, also while the chosen monitor is not connected
    return out;
}

// Keeps one strip per wanted taskbar: creates them (again after an Explorer restart, which takes the old ones
// with it), and removes the ones no longer wanted.
void Sync() {
    std::vector<HWND> bars = WantedBars();
    for (auto it = g_strips.begin(); it != g_strips.end();) {
        bool keep = std::find(bars.begin(), bars.end(), it->bar) != bars.end() && it->wnd &&
                    IsWindow(it->wnd) && (!it->bar || (IsWindow(it->bar) && GetParent(it->wnd) == it->bar));
        if (keep) {
            ++it;
            continue;
        }
        DestroyStrip(*it);
        it = g_strips.erase(it);
    }
    std::vector<HWND> measured;
    for (HWND b : bars) {
        if (b)
            measured.push_back(b);
        if (std::any_of(g_strips.begin(), g_strips.end(), [b](const Strip& s) { return s.bar == b; }))
            continue;
        Strip s;
        s.bar = b;
        s.wnd = b ? CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE, kClass, L"", WS_CHILD | WS_CLIPSIBLINGS,
                                    0, 0, 1, 1, b, nullptr, g_inst, nullptr)
                  : CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
                                    kClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_inst, nullptr);
        if (s.wnd)
            g_strips.push_back(std::move(s));
    }
    widget::MeasureTaskbars(measured);
}

void UpdateAll(bool repaint) {
    if (!g_enabled)
        return;
    MatchVolume();
    Sync();
    for (auto& s : g_strips)
        Update(s, repaint);
}

bool AdjustVolume(int delta, int& remainder) {
    if (g_volKey.empty() || g_volPct < 0)
        return false;
    int pct = app_volume::ApplyWheel(g_volPct, delta, remainder);
    if (pct != g_volPct) {
        app_volume::SetVolume(g_volKey, app_volume::ToScalar(pct));
        g_volPending = pct;
        g_volPendingUntil = GetTickCount64() + 1500;
        UpdateAll(true);
    }
    return true;
}

void DestroyGhost();

void DestroyAll() {
    std::vector<Strip> strips;
    strips.swap(g_strips);
    for (auto& s : strips)
        DestroyStrip(s);
    widget::MeasureTaskbars({});
    g_armed = g_dragging = false;
    DestroyGhost();
}

// ---- input -------------------------------------------------------------------------------------------------------

int ButtonAt(const Strip& s, POINT p) {
    for (int i = 0; i < kParts; i++)
        if (IsButton(i) && s.layout.on[i] && PtInRect(&s.layout.part[i], p))
            return ButtonEnabled(i) ? i : kNone;
    return kNone;
}

// True over a button the source offers, or a greyed one (which must not start a drag either).
bool OverButton(const Strip& s, POINT p) {
    for (int i = 0; i < kParts; i++)
        if (IsButton(i) && s.layout.on[i] && PtInRect(&s.layout.part[i], p))
            return true;
    return false;
}

void Click(const Strip& s, int part) {
    if (part == kPlay && (!g_snap.active || (!g_snap.playing && musicbar::canResumeLinked(g_snap.appId)))) {
        musicbar::playIdle();
        return;
    }
    if (part == kDislike) {
        musicbar::snooze();
        return;
    }
    if (part == kLike) {
        musicbar::rateTrack(false);
        return;
    }
    if (part == kAdd) {
        musicbar::addTrack();
        return;
    }
    if (part == kVolume) { // a slider for the playing app, next to the button
        RECT r = s.layout.part[kVolume];
        MapWindowPoints(s.wnd, nullptr, reinterpret_cast<POINT*>(&r), 2);
        volume_popup::ToggleApp(g_inst, g_volKey, r);
    } else if (part == kPrev)
        media_session::Send(media_session::Command::Previous);
    else if (part == kNext)
        media_session::Send(media_session::Command::Next);
    else if (part == kPlay)
        media_session::Send(media_session::Command::PlayPause);
}

#include "player_card.h"

bool CanDrag(const Strip&) {
    return !g_set.locked;
}

// The taskbar under `pt` that can show the strip: the main one or another monitor's; null over the desktop.
HWND TaskbarAt(POINT pt) {
    std::vector<HWND> bars = widget::OtherTaskbars();
    bars.insert(bars.begin(), FindWindowW(L"Shell_TrayWnd", nullptr));
    for (HWND b : bars) {
        RECT r{};
        if (b && IsWindowVisible(b) && GetWindowRect(b, &r) && PtInRect(&r, pt))
            return b;
    }
    return nullptr;
}

void DestroyGhost() {
    DestroyStrip(g_ghost);
    g_ghost = Strip{};
}

// The floating copy under the mouse, at the DPI of the monitor it is on, held where the strip was grabbed.
void MoveGhost(POINT c) {
    if (!g_ghost.wnd)
        return;
    const int dpi = MonitorDpi(MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST));
    if (!g_ghost.painted || g_ghost.layout.dpi != dpi)
        Paint(g_ghost, MakeLayout(Shape::Float, dpi, 0, !g_snap.active));
    if (!g_ghost.painted)
        return;
    int x = c.x - (int)std::lround(g_grabFrac * g_ghost.layout.w), y = c.y - g_ghost.layout.h / 2;
    SetWindowPos(g_ghost.wnd, HWND_TOPMOST, x, y, g_ghost.layout.w, g_ghost.layout.h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void BeginDrag(Strip& s) {
    g_dragging = true;
    const bool column = s.layout.shape == Shape::Column;
    const int len = column ? s.layout.h : s.layout.w;
    g_grabFrac = len > 0 ? std::clamp((double)(column ? g_grab.y : g_grab.x) / len, 0.0, 1.0) : 0.5;
    if (!s.bar)
        return;
    DestroyGhost();
    g_ghost.wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOPMOST |
                                      WS_EX_TOOLWINDOW,
                                  kClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_inst, nullptr);
    POINT c;
    GetCursorPos(&c);
    MoveGhost(c);
}

// Moves the floating strip with the mouse, kept inside the work area of the monitor under the cursor.
void DragTo(Strip& s, POINT cursor) {
    if (s.bar) {
        MoveGhost(cursor);
        return;
    }
    RECT r{};
    GetWindowRect(s.wnd, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    strip_place::Rect work = WorkArea(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST));
    int x = std::clamp((int)(cursor.x - g_grab.x), work.left, std::max(work.left, work.right - w));
    int y = std::clamp((int)(cursor.y - g_grab.y), work.top, std::max(work.top, work.bottom - h));
    SetWindowPos(s.wnd, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
    s.placed = RECT{x, y, x + w, y + h};
}

// Puts the strip on taskbar `bar` where it was let go at `c` (kDragged). Dropped on another taskbar than its own, it
// moves to that monitor.
void DropOnTaskbar(const Strip& s, HWND bar, POINT c) {
    RECT br{};
    GetWindowRect(bar, &br);
    strip_place::Taskbar t;
    t.bar = {br.left, br.top, br.right, br.bottom};
    t.vertical = br.bottom - br.top > br.right - br.left;
    // The grabbed point stays under the mouse; moved between a horizontal and a vertical shape, it centres on it.
    const bool fromColumn = s.layout.shape == Shape::Column;
    const int len = fromColumn ? s.layout.h : s.layout.w, along = t.vertical ? c.y : c.x;
    int centre = t.vertical == fromColumn ? along + (int)std::lround((0.5 - g_grabFrac) * len) : along;
    // Save the spot it snaps to (beside the battery strip when dropped on it), not the raw drop point: it then stays
    // there, instead of jumping onto the drop point whenever the battery strip moves or changes size.
    strip_place::Taskbar bars;
    RECT client{};
    if (widget::ReadTaskbar(bar, bars) && GetClientRect(bar, &client)) {
        const int dpi = WindowDpi(bar);
        Layout L = MakeLayout(t.vertical ? Shape::Column : Shape::Row, dpi,
                              t.vertical ? client.right : client.bottom, !g_snap.active);
        int snapped = 0;
        if (strip_place::DropCentre(bars, {}, 0, centre, t.vertical ? L.h : L.w, t.vertical ? L.w : L.h,
                                    MulDiv(4, dpi, 96), snapped))
            centre = snapped;
    }
    g_set.along = strip_place::AlongFraction(t, centre);
    WriteDword(L"NowPlayingAlong", g_set.along);
    g_set.mode = kDragged;
    WriteDword(L"NowPlayingSpot", g_set.mode);
    if (bar != s.bar) {
        g_set.monitor =
            bar == FindWindowW(L"Shell_TrayWnd", nullptr) ? L"main" : widget::TaskbarMonitorId(bar);
        WriteString(L"NowPlayingMonitor", g_set.monitor);
    }
}

// Ends a drag. `commit`: the button was let go; otherwise the capture was taken away (the floating strip keeps
// where it got to, a taskbar strip stays put). Over a taskbar the strip goes into it; a taskbar strip let go over
// the desktop floats there. Strips that change are re-created from the sink window, not inside their own messages.
void EndDrag(Strip& s, bool commit) {
    bool moved = g_dragging;
    g_armed = g_dragging = false;
    if (!moved)
        return;
    POINT c{};
    HWND bar = commit && GetCursorPos(&c) ? TaskbarAt(c) : nullptr;
    if (bar) {
        DropOnTaskbar(s, bar, c);
        DestroyGhost();
        PostMessageW(g_sink, WM_REPLACE, 0, 0);
    } else if (!s.bar) {
        SaveFloatPosition(s);
        Update(s, false); // settles at the saved spot, at the new monitor's DPI
    } else if (commit && g_ghost.wnd && g_ghost.painted) {
        RECT r{};
        GetWindowRect(g_ghost.wnd, &r);
        HMONITOR mon = MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);
        strip_place::FloatFractions(WorkArea(mon), r.right - r.left, r.bottom - r.top,
                                    FloatMargin(g_ghost.layout.dpi), r.left, r.top, g_set.fx, g_set.fy);
        g_set.floatMonitor = widget::MonitorIdOf(mon);
        SaveFloat();
        g_set.mode = kFloat;
        WriteDword(L"NowPlayingSpot", g_set.mode);
        DestroyGhost();
        PostMessageW(g_sink, WM_REPLACE, 0, 0);
    } else {
        DestroyGhost();
    }
}

LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Strip* s = Find(h);
    if (!s)
        return DefWindowProcW(h, msg, wp, lp);
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && CanDrag(*s)) {
            POINT p;
            GetCursorPos(&p);
            ScreenToClient(h, &p);
            SetCursor(LoadCursorW(
                nullptr, MAKEINTRESOURCEW(OverButton(*s, p) ? 32512 : 32646))); // IDC_ARROW / IDC_SIZEALL
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE: {
        POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
        if (g_armed) {
            POINT c;
            GetCursorPos(&c);
            if (!g_dragging && (abs(c.x - g_downAt.x) > GetSystemMetrics(SM_CXDRAG) ||
                                abs(c.y - g_downAt.y) > GetSystemMetrics(SM_CYDRAG)))
                BeginDrag(*s);
            if (g_dragging)
                DragTo(*s, c);
            return 0;
        }
        if (!s->tracking) {
            TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
            s->tracking = TrackMouseEvent(&t) != FALSE;
        }
        int hot = ButtonAt(*s, p);
        if (hot != s->hot) {
            s->hoverTick = GetTickCount64();
            s->hot = hot;
            Paint(*s, s->layout);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        s->tracking = false;
        s->hoverTick = GetTickCount64();
        s->hot = kNone;
        Paint(*s, s->layout);
        return 0;
    case WM_RBUTTONUP: {
        POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
        if (ButtonAt(*s, p) == kDislike)
            musicbar::menuRequest(true);
        else
            card::toggle(s->wnd);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
        s->pressed = ButtonAt(*s, p);
        if (s->pressed != kNone) {
            SetCapture(h);
            Paint(*s, s->layout);
        } else if (CanDrag(*s) && !OverButton(*s, p)) {
            // Drag by the art or the empty area (only once the mouse moves, so a click does nothing).
            RECT r{};
            GetWindowRect(h, &r);
            GetCursorPos(&g_downAt);
            g_grab = POINT{g_downAt.x - r.left, g_downAt.y - r.top};
            g_armed = true;
            SetCapture(h);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
        int b = s->pressed; // read first: ReleaseCapture sends WM_CAPTURECHANGED, which clears it
        bool drag = g_armed;
        if (drag)
            EndDrag(*s, true);
        ReleaseCapture();
        s = Find(h);
        if (!s)
            return 0;
        s->pressed = kNone;
        if (b != kNone) {
            if (ButtonAt(*s, p) == b)
                Click(*s, b);
            Paint(*s, s->layout);
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        s->pressed = kNone;
        if (g_armed)
            EndDrag(*s, false); // capture taken away mid-drag
        return 0;
    case WM_DPICHANGED: // the floating strip reached a monitor with another scale: redraw at its DPI
        if (!s->bar) {
            Paint(*s, MakeLayout(Shape::Float, HIWORD(wp) ? HIWORD(wp) : 96, 0, !g_snap.active));
            if (g_dragging) { // keep the grab point inside the resized strip
                g_grab.x = std::min<LONG>(g_grab.x, s->layout.w - 1);
                g_grab.y = std::min<LONG>(g_grab.y, s->layout.h - 1);
            }
        }
        return 0;
    case WM_MOUSEWHEEL: // the playing app's volume, anywhere over the strip
        AdjustVolume(GET_WHEEL_DELTA_WPARAM(wp), g_wheelRemainder);
        return 0;
    case WM_DISPLAYCHANGE: // resolution or monitors changed: back to the saved spot, on screen
        if (!s->bar && !g_dragging)
            Update(*s, false);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// Receives the snapshot notices: a message-only window, so they keep arriving while the strips are hidden or
// being re-created after an Explorer restart. Its timer follows the taskbars once a second.
LRESULT CALLBACK SinkProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SETTINGCHANGE) {
        motionEnabled = !kui::MotionOff();
        UpdateAll(true);
        return 0;
    }
    if (msg == WM_MEDIA || (msg == WM_TIMER && wp == kTrackGapTimer)) {
        auto next = media_session::Get();
        // Keep the last strip and card while SMTC replaces the track. Re-read
        // the live snapshot on timeout instead of publishing a queued blank.
        auto now = GetTickCount64();
        bool pending = trackGap.until != 0;
        if (trackGap.defer(g_snap.active, next.active, now)) {
            if (pending && msg == WM_MEDIA)
                return 0;
            if (SetTimer(h, kTrackGapTimer, UINT(trackGap.until - now), nullptr))
                return 0;
        }
        if (pending) {
            KillTimer(h, kTrackGapTimer);
            card::poll = 0;
        }
        trackGap = {};
        if (next.title != g_snap.title || next.artist != g_snap.artist || !songStart)
            songStart = GetTickCount64();
        motionEnabled = !kui::MotionOff();
        if (next.artVersion != g_snap.artVersion || next.art.empty() != g_snap.art.empty())
            kui::theme::cover = kui::X(player::tint(next.art.pixels(), false, kui::theme::fallback));
        if (g_snap.appId != next.appId) {
            notification.clear();
            flashAction = 0;
            g_volPending = -1;
        }
        g_snap = std::move(next);
        ++card::snapshotRevision;
        musicbar::trackChanged();
        UpdateAll(true);
        return 0;
    }
    if (msg ==
        WM_APPVOL) { // another app's level changed, or apps came and went: redraw only if the playing app's did
        std::wstring key = g_volKey;
        int pct = g_volPct;
        bool muted = g_volMuted;
        MatchVolume();
        if (key != g_volKey || pct != g_volPct || muted != g_volMuted)
            UpdateAll(true);
        return 0;
    }
    if (msg == WM_REPLACE) {
        UpdateAll(true);
        return 0;
    }
    if (msg == WM_TIMER && wp == 2) {
        static bool wasAnimating = false;
        bool animating = (motionEnabled && (g_snap.playing || musicbar::pendingAction())) || Flash() > 0;
        if (!g_dragging)
            for (auto& strip : g_strips) {
                if (strip.painted && IsWindowVisible(strip.wnd) &&
                    (strip.marquee || strip.fading || animating || wasAnimating))
                    Animate(strip);
            }
        wasAnimating = animating;
        if (!animating && !g_dragging &&
            std::none_of(g_strips.begin(), g_strips.end(), [](const Strip& strip) {
                return strip.painted && (strip.marquee || strip.fading) && IsWindowVisible(strip.wnd);
            })) {
            KillTimer(h, 2);
            framesRunning = false;
        }
        return 0;
    }
    if (msg == WM_TIMER && wp == kTimer) {
        if (!notification.empty() && GetTickCount64() >= noticeEnd) {
            notification.clear();
            UpdateAll(true);
        } else
            UpdateAll(false);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// ---- menu --------------------------------------------------------------------------------------------------------

// Command offsets from the menu's first id.
enum MenuCmd : UINT {
    kCmdMode = 0, // + Mode
    kCmdMain = 8,
    kCmdAll,
    kCmdGone,         // which taskbars
    kCmdMonitor = 16, // + index into g_menuMonitors (up to 32)
    kCmdLock = 60,
    kCmdReset,
};

constexpr UINT firstId = 100;
std::vector<widget::MonitorOption> g_menuMonitors;

void Apply() {
    if (!g_enabled)
        return;
    // Switching between the taskbar and the floating window re-creates the strip.
    UpdateAll(true);
}

} // namespace

namespace now_playing {
bool VolumeStep(bool louder) {
    if (!g_enabled || !g_snap.active || media_session::Get().appId != g_snap.appId)
        return false;
    MatchVolume();
    int remainder = 0;
    return AdjustVolume(louder ? WHEEL_DELTA : -WHEEL_DELTA, remainder);
}

// Borrowed on the UI thread, only during a menu frame.
const media_session::Snapshot& MenuTrack() {
    return g_snap;
}

const std::wstring& MenuAudio() {
    return g_volKey;
}

void Enable(HINSTANCE inst) {
    motionEnabled = !kui::MotionOff();
    if (g_enabled)
        return;
    LoadSettings();
    g_inst = inst;
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = Proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
        wc.lpszClassName = kClass;
        WNDCLASSEXW sink{sizeof(sink)};
        sink.lpfnWndProc = SinkProc;
        sink.hInstance = inst;
        sink.lpszClassName = L"MusicBarNowPlayingSink";
        registered = RegisterClassExW(&wc) != 0 && RegisterClassExW(&sink) != 0;
    }
    if (!g_sink)
        g_sink = CreateWindowExW(0, L"MusicBarNowPlayingSink", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                 inst, nullptr);
    if (!g_sink)
        return;
    g_enabled = true;
    g_snap = media_session::Snapshot{};
    kui::theme::cover = kui::theme::fallback;
    SetTimer(g_sink, kTimer, 1000, nullptr);
    media_session::Start(g_sink, WM_MEDIA);
    app_volume::Subscribe(g_sink, WM_APPVOL);
    UpdateAll(true);
}

void Disable() {
    card::close();
    if (!g_enabled)
        return;
    g_enabled = false;
    framesRunning = false;
    media_session::Stop();
    app_volume::Unsubscribe(g_sink);
    trackGap = {};
    if (g_sink) {
        KillTimer(g_sink, kTimer);
        KillTimer(g_sink, 2);
        KillTimer(g_sink, kTrackGapTimer);
    }
    DestroyAll();
    textMask.reset();
    g_snap = media_session::Snapshot{};
    kui::theme::cover = kui::theme::fallback;
}

void RefreshMotion() {
    motionEnabled = !kui::MotionOff();
    if (g_enabled)
        UpdateAll(true);
}

void FillPosition(HMENU sub) {
    LoadSettings();
    const UINT on = g_enabled ? 0 : MF_GRAYED;
    const wchar_t* modes[kModes] = {nullptr,
                                    ui18::TaskbarLeft(),
                                    ui18::NextToTheTaskbarApps(),
                                    ui18::CentredInTheFreeSpace(),
                                    ui18::FloatOnTheDesktop(),
                                    ui18::WhereYouDraggedIt()};
    for (int i = kFarLeft; i < kModes; i++) {
        if (i == kFloat)
            AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
        if (i == kDragged && g_set.along < 0)
            continue; // offered once it has been dragged onto a taskbar
        AppendMenuW(sub, MF_STRING | on, firstId + kCmdMode + i, modes[i]);
    }
    CheckMenuRadioItem(sub, firstId + int(kCmdMode) + int(kFarLeft),
                       firstId + int(kCmdMode) + int(kModes) - 1, firstId + kCmdMode + g_set.mode,
                       MF_BYCOMMAND);

    // Which taskbars, with more than one monitor (or a chosen one that is unplugged).
    g_menuMonitors = widget::OtherMonitors();
    if (g_menuMonitors.size() > 32)
        g_menuMonitors.resize(32);
    const bool specific = g_set.monitor != L"main" && g_set.monitor != L"all";
    if (!g_menuMonitors.empty() || specific) {
        const UINT f = MF_STRING | (g_enabled && g_set.mode != kFloat ? 0 : MF_GRAYED);
        AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(sub, f, firstId + kCmdMain, ui18::MainTaskbar());
        UINT checked = g_set.monitor == L"all" ? kCmdAll : kCmdMain;
        std::vector<std::wstring> ids;
        for (const auto& m : g_menuMonitors)
            ids.push_back(m.id);
        int chosen = specific ? widget::FindMonitor(ids, g_set.monitor) : -1;
        for (UINT i = 0; i < g_menuMonitors.size(); i++) {
            AppendMenuW(sub, f, firstId + kCmdMonitor + i,
                        ui18::format(ui18::MonitorOnly(), {{L"monitor", g_menuMonitors[i].label}}).c_str());
            if ((int)i == chosen)
                checked = kCmdMonitor + i;
        }
        if (specific && chosen < 0) { // unplugged: the main taskbar shows the strip meanwhile
            AppendMenuW(sub, MF_STRING | MF_GRAYED, firstId + kCmdGone, ui18::DisconnectedMonitor());
            checked = kCmdGone;
        }
        AppendMenuW(sub, f, firstId + kCmdAll, ui18::EveryTaskbar());
        CheckMenuRadioItem(sub, firstId + kCmdMain, firstId + kCmdMonitor + 31, firstId + checked,
                           MF_BYCOMMAND);
    }

    const UINT movedOn = g_enabled && (g_set.mode == kFloat || g_set.mode == kDragged) ? 0 : MF_GRAYED;
    AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(sub, MF_STRING | on | (g_set.locked ? MF_CHECKED : 0), firstId + kCmdLock,
                ui18::LockPosition());
    AppendMenuW(sub, MF_STRING | movedOn, firstId + kCmdReset, ui18::ResetPosition());
}

bool Command(UINT cmd) {
    if (cmd < firstId || cmd >= firstId + kMenuIds)
        return false;
    LoadSettings();
    const UINT c = cmd - firstId;
    if (c >= kCmdMode + kFarLeft && c < kCmdMode + kModes) {
        if (c - kCmdMode == kDragged && g_set.along < 0)
            return true;
        g_set.mode = (int)(c - kCmdMode);
        WriteDword(L"NowPlayingSpot", g_set.mode);
    } else if (c == kCmdMain || c == kCmdAll) {
        g_set.monitor = c == kCmdMain ? L"main" : L"all";
        WriteString(L"NowPlayingMonitor", g_set.monitor);
    } else if (c >= kCmdMonitor && c < kCmdMonitor + g_menuMonitors.size()) {
        g_set.monitor = g_menuMonitors[c - kCmdMonitor].id;
        WriteString(L"NowPlayingMonitor", g_set.monitor);
    } else if (c == kCmdLock) {
        g_set.locked = !g_set.locked;
        WriteDword(L"NowPlayingLocked", g_set.locked);
    } else if (
        c ==
        kCmdReset) { // floating: back to the bottom-right corner of the main monitor; dragged: next to the levels
        if (g_set.mode == kDragged) {
            g_set.mode = kAfterApps;
            WriteDword(L"NowPlayingSpot", g_set.mode);
        } else {
            g_set.fx = g_set.fy = 10000;
            g_set.floatMonitor.clear();
            SaveFloat();
        }
    }
    Apply();
    return true;
}

} // namespace now_playing

void musicbar::refresh() {
    if (g_enabled)
        UpdateAll(true);
}

void musicbar::notify(const std::wstring& msg) {
    notification = msg;
    noticeEnd = GetTickCount64() + 3200;
    musicbar::refresh();
}

void musicbar::flash(int action) {
    flashAction = action;
    flashStart = GetTickCount64();
    RequestFrames();
}
