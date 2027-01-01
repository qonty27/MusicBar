// Adapted for MusicBar, 2026-12-27. See README.md#credits.
#include "volume_popup.h"
#include "ui_theme.h"

#include "app_volume.h"
#include "i18n.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

namespace {

using app_volume::ToPercent;
using app_volume::ToScalar;

constexpr UINT WM_APPVOL = WM_APP + 21; // from app_volume: the snapshot changed
constexpr UINT_PTR kWatchTimer = 1;     // backup for click-outside when Windows kept us out of the foreground
const wchar_t* kClass = L"MusicBarStudioVolume";

HWND g_wnd;
std::wstring g_singleKey;
RECT g_anchor{};
ULONGLONG g_closedAt; // Suppress reopening on the click that closed the popup.
std::wstring g_closedKey;
app_volume::Snapshot g_snap;

int g_dpi = 96;

int Px(int v) {
    return MulDiv(v, g_dpi, 96);
}

// ---- layout of the last render (window pixels), for hit testing ---------------------------------

struct Row {
    std::wstring key;           // App::key
    RECT row{}, band{}, mute{}; // the whole row, the slider's mouse band, the mute button
    int x0 = 0, x1 = 0;         // the slider's value range (thumb centre at 0 and 100)
    int pct = 0;
    bool muted = false;
};

std::vector<Row> g_rows;
RECT g_list{};

enum Part { kNoPart, kSlider, kMute };

int g_hotRow = -1;
Part g_hotPart = kNoPart;
int g_dragRow = -1;
std::wstring g_dragKey;
int g_focus = -1; // row with the keyboard focus (drawn only after a key was used)
bool g_keyboard = false;
int g_wheelRemainder = 0;

struct Pending {
    int pct = -1, muted = -1;
    ULONGLONG until = 0;
};

std::map<std::wstring, Pending> g_pending; // by key

// ---- drawing ------------------------------------------------------------------------------------

int MonitorDpi(HMONITOR mon) {
    using Fn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static HMODULE shcore = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static Fn fn =
        shcore ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(shcore, "GetDpiForMonitor")))
               : nullptr;
    UINT x = 96, y = 96;
    if (!fn || FAILED(fn(mon, 0, &x, &y)) || !x)
        x = 96;
    return (int)x;
}

// ---- values -------------------------------------------------------------------------------------

void Shown(const std::wstring& key, int snapPct, bool snapMuted, int& pct, bool& muted) {
    pct = snapPct;
    muted = snapMuted;
    auto it = g_pending.find(key);
    if (it == g_pending.end())
        return;
    if (GetTickCount64() > it->second.until && g_dragRow < 0) {
        g_pending.erase(it);
        return;
    }
    if (it->second.pct >= 0)
        pct = it->second.pct;
    if (it->second.muted >= 0)
        muted = it->second.muted != 0;
}

void SetPct(const Row& r, int pct) {
    pct = std::min(100, std::max(0, pct));
    Pending& p = g_pending[r.key];
    p.pct = pct;
    p.until = GetTickCount64() + 1500;
    app_volume::SetVolume(r.key, ToScalar(pct));
}

void FlipMute(const Row& r) {
    bool m = !r.muted;
    Pending& p = g_pending[r.key];
    p.muted = m ? 1 : 0;
    p.until = GetTickCount64() + 1500;
    app_volume::SetMute(r.key, m);
}

void Render();

void Close() {
    if (!g_wnd || !IsWindowVisible(g_wnd))
        return;
    if (GetCapture() == g_wnd)
        ReleaseCapture();
    KillTimer(g_wnd, kWatchTimer);
    ShowWindow(g_wnd, SW_HIDE);
    app_volume::Unsubscribe(g_wnd);
    g_closedAt = GetTickCount64();
    g_closedKey = g_singleKey;
    g_dragRow = g_hotRow = g_focus = -1;
    g_hotPart = kNoPart;
    g_keyboard = false;
    g_pending.clear();
}

void Render() {
    if (!g_wnd || !IsWindowVisible(g_wnd))
        return;
    g_snap = app_volume::Get();

    HMONITOR mon = MonitorFromRect(&g_anchor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    g_dpi = MonitorDpi(mon);

    // The one app: gone (its sessions ended) -> close.
    const auto appIt = std::find_if(g_snap.apps.begin(), g_snap.apps.end(),
                                    [](const auto& a) { return a.key == g_singleKey; });
    const bool found = appIt != g_snap.apps.end();
    if (g_snap.ready && !found) {
        Close();
        return;
    }

    // A single audio source. All geometry is in DIPs except for mouse hit tests.
    const auto t = kui::theme::palette();
    const int W = Px(312), H = Px(92);
    kui::Canvas cv(W, H, g_dpi / 96.f);
    if (!cv.px)
        return;
    cv.Clear(0);
    cv.Box(0, 0, 312, 92, 18, t.card);
    if (!kui::theme::minimal) {
        for (int x = 0; x < Px(152); ++x) {
            float q = 1.f - float(x) / Px(152);
            auto wash = kui::Mix(t.card, t.acc, q * q * .0017f * kui::theme::glowPercent);
            for (int y = 0; y < H; ++y) {
                auto& pixel = cv.px[y * W + x];
                if ((pixel >> 24) == 255)
                    pixel = wash;
            }
        }
    }
    cv.Ring(0, 0, 312, 92, 18, 1, kui::Fade(t.fg, .11f));
    g_rows.clear();
    g_list = {0, 0, W, H};
    if (!found) {
        cv.Text(ui18::Loading(), 16, 0, 280, 92, 14, 500, t.sub, kui::Center);
    } else {
        Row r;
        r.key = appIt->key;
        Shown(r.key, ToPercent(appIt->volume), appIt->muted, r.pct, r.muted);
        r.row = g_list;
        r.mute = {Px(12), Px(24), Px(56), Px(68)};
        r.band = {Px(61), Px(42), Px(304), Px(85)};
        r.x0 = Px(70);
        r.x1 = Px(292);
        g_rows.push_back(r);
        const bool active = g_hotPart == kSlider || g_dragRow == 0;
        const auto color = r.muted ? t.sub : t.acc;
        cv.Disc(34, 46, 21, kui::Fade(color, g_hotPart == kMute ? .25f : .12f));
        cv.Icon(r.muted || !r.pct ? "volumeoff" : "volume", 22, 34, 24, color, 1.8f);
        auto label = appIt->system         ? std::wstring(ui18::SystemSounds())
                     : appIt->name.empty() ? std::wstring(ui18::UnknownApp())
                                           : appIt->name;
        cv.Text(label, 68, 12, 164, 29, 14, 550, t.fg, kui::Left, kui::Body);
        cv.Text(std::to_wstring(r.pct) + L"%", 234, 11, 62, 30, 18, 600, color, kui::Right, kui::Studio);
        // Fader with ten graduation marks and a contrasting playhead.
        const float end = 70.f + 2.22f * r.pct;
        cv.Box(70, 55, 222, 6, 3, t.track);
        if (r.pct)
            cv.Box(70, 55, end - 70, 6, 3, color);
        for (int i = 0; i <= 10; ++i) {
            float x = 70.f + i * 22.2f;
            cv.Box(x - .7f, 69, 1.4f, i % 5 ? 3.f : 6.f, .7f,
                   kui::Fade(i * 10 <= r.pct ? color : t.sub, .55f));
        }
        if (active)
            cv.Disc(end, 58, 12, kui::Fade(color, .16f));
        cv.Disc(end, 58, active ? 8.f : 6.5f, color);
        cv.Disc(end, 58, 2.4f, t.card);
        if (g_keyboard)
            cv.Ring(4, 4, 304, 84, 15, 1.5f, t.acc);
    }

    // Position: by the speaker button.
    const RECT& work = mi.rcWork;
    int x, top;
    if (g_anchor.right <= work.left || g_anchor.left >= work.right) {
        // a button on a left / right taskbar: beside the taskbar, level with the button
        x = g_anchor.right <= work.left ? work.left + Px(8) : work.right - Px(8) - W;
        top = (g_anchor.top + g_anchor.bottom) / 2 - H / 2;
    } else {
        x = (g_anchor.left + g_anchor.right) / 2 - W / 2;
        bool below = (g_anchor.top + g_anchor.bottom) / 2 < (mi.rcMonitor.top + mi.rcMonitor.bottom) / 2;
        top = below ? g_anchor.bottom + Px(8) : g_anchor.top - Px(8) - H;
    }
    x = std::max((int)mi.rcMonitor.left + Px(4), std::min(x, (int)mi.rcMonitor.right - Px(4) - W));
    top = std::max((int)mi.rcMonitor.top + Px(4), std::min(top, (int)mi.rcMonitor.bottom - Px(4) - H));

    SIZE sz{W, H};
    POINT src{}, dst{x, top};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_wnd, nullptr, &dst, &sz, cv.dc, &src, 0, &blend, ULW_ALPHA);
}

// ---- input --------------------------------------------------------------------------------------

int RowAt(POINT p) {
    for (size_t i = 0; i < g_rows.size(); i++) {
        if ((p.y < g_list.top || p.y >= g_list.bottom))
            continue;
        if (PtInRect(&g_rows[i].row, p))
            return (int)i;
    }
    return -1;
}

Part PartAt(POINT p, int row) {
    if (row < 0)
        return kNoPart;
    if (PtInRect(&g_rows[(size_t)row].mute, p))
        return kMute;
    if (PtInRect(&g_rows[(size_t)row].band, p))
        return kSlider;
    return kNoPart;
}

void DragTo(int x) {
    if (g_dragRow < 0 || g_dragRow >= (int)g_rows.size())
        return;
    Row& r = g_rows[(size_t)g_dragRow];
    if (r.key != g_dragKey)
        return; // the list changed under the mouse
    int pct = app_volume::PercentAt(x, r.x0, r.x1);
    if (pct != r.pct) {
        SetPct(r, pct);
        Render();
    }
}

// The row the keyboard works on: the focused one, else the first.
int KeyRow() {
    if (g_rows.empty())
        return -1;
    if (g_focus < 0 || g_focus >= (int)g_rows.size())
        g_focus = 0;
    return g_focus;
}

LRESULT CALLBACK Proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE)
            Close();
        return 0;
    case WM_APPVOL:
        Render();
        return 0;
    case WM_DPICHANGED:
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        Render();
        return 0;
    case WM_TIMER:
        if (wp == kWatchTimer && GetForegroundWindow() != h) {
            // Windows can refuse us the foreground (then no WA_INACTIVE comes): close on a click elsewhere.
            POINT p;
            GetCursorPos(&p);
            RECT wr;
            GetWindowRect(h, &wr);
            bool down =
                (GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) &
                0x8000;
            if (down && !PtInRect(&wr, p) && GetCapture() != h)
                Close();
        }
        return 0;
    case WM_MOUSEMOVE: {
        POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
        if (g_dragRow >= 0) {
            DragTo(p.x);
            return 0;
        }
        int row = RowAt(p);
        Part part = PartAt(p, row);
        if (row != g_hotRow || part != g_hotPart) {
            g_hotRow = row;
            g_hotPart = part;
            Render();
        }
        TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (g_dragRow < 0 && (g_hotRow != -1 || g_hotPart != kNoPart)) {
            g_hotRow = -1;
            g_hotPart = kNoPart;
            Render();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
        int row = RowAt(p);
        Part part = PartAt(p, row);
        g_keyboard = false;
        if (part == kSlider) {
            g_dragRow = row;
            g_dragKey = g_rows[(size_t)row].key;
            g_focus = row;
            SetCapture(h);
            DragTo(p.x);
            Render();
        } else if (part == kMute) {
            g_focus = row;
            FlipMute(g_rows[(size_t)row]);
            Render();
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        bool dragging = g_dragRow >= 0; // read first: ReleaseCapture sends WM_CAPTURECHANGED
        if (dragging)
            DragTo((short)LOWORD(lp));
        g_dragRow = -1;
        if (GetCapture() == h)
            ReleaseCapture();
        if (dragging)
            Render();
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (g_dragRow >= 0) {
            g_dragRow = -1;
            Render();
        }
        return 0;
    case WM_MOUSEWHEEL: {
        POINT p{(short)LOWORD(lp), (short)HIWORD(lp)};
        ScreenToClient(h, &p);
        int row = RowAt(p);
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        bool overSlider = row >= 0;
        if (overSlider) {
            const Row& r = g_rows[(size_t)row];
            int pct = app_volume::ApplyWheel(r.pct, delta, g_wheelRemainder);
            if (pct != r.pct)
                SetPct(r, pct);
        }
        Render();
        return 0;
    }
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE) {
            Close();
            return 0;
        }
        // Only the keys it uses: the rest (volume and media keys among them) go on to Windows.
        static const WPARAM used[] = {VK_UP,   VK_DOWN, VK_TAB, VK_LEFT,  VK_RIGHT,  VK_PRIOR,
                                      VK_NEXT, VK_HOME, VK_END, VK_SPACE, VK_RETURN, 'M'};
        if (std::find(std::begin(used), std::end(used), wp) == std::end(used))
            break;
        int row = KeyRow();
        g_keyboard = true;
        if (row < 0)
            return 0;
        const Row r = g_rows[(size_t)row];
        switch (wp) {
        case VK_UP:
        case VK_DOWN:
        case VK_TAB:
            break;
        case VK_LEFT:
            SetPct(r, r.pct - 1);
            break;
        case VK_RIGHT:
            SetPct(r, r.pct + 1);
            break;
        case VK_PRIOR:
            SetPct(r, r.pct + 10);
            break;
        case VK_NEXT:
            SetPct(r, r.pct - 10);
            break;
        case VK_HOME:
            SetPct(r, 0);
            break;
        case VK_END:
            SetPct(r, 100);
            break;
        case VK_SPACE:
        case VK_RETURN:
        case 'M':
            FlipMute(r);
            break;
        default:
            break;
        }
        Render();
        return 0;
    }
    case WM_MOUSEACTIVATE:
        return MA_ACTIVATE;
    case WM_CLOSE:
        Close();
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

bool EnsureWindow(HINSTANCE inst) {
    if (g_wnd)
        return true;
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = Proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClass, ui18::AppVolumes(),
                            WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, nullptr);
    return g_wnd != nullptr;
}

void Open(HINSTANCE inst, const std::wstring& key, const RECT& anchor) {
    if (!EnsureWindow(inst))
        return;
    Close();
    SetWindowTextW(g_wnd, ui18::AppVolumes());
    g_singleKey = key;
    g_anchor = anchor;
    g_wheelRemainder = 0;
    app_volume::Subscribe(g_wnd, WM_APPVOL);
    // Shown at once (with what is known so far); the snapshot fills in through WM_APPVOL.
    ShowWindow(g_wnd, SW_SHOW);
    Render();
    SetForegroundWindow(g_wnd);
    SetFocus(g_wnd);
    SetTimer(g_wnd, kWatchTimer, 100, nullptr);
}

} // namespace

namespace volume_popup {

void ToggleApp(HINSTANCE inst, const std::wstring& key, const RECT& anchor) {
    if (IsOpen() && g_singleKey == key) {
        Close();
        return;
    }
    // The click on the button that opened it took the focus away and closed it a moment ago: leave it closed.
    if (!IsOpen() && g_closedKey == key && GetTickCount64() - g_closedAt < 400)
        return;
    Open(inst, key, anchor);
}

void Close() {
    ::Close();
}

bool IsOpen() {
    return g_wnd && IsWindowVisible(g_wnd);
}

} // namespace volume_popup
