// Adapted from BatteryHub widget.cpp for MusicBar, 2026-12-27. See README.md#credits.
#include "widget.h"
#include <ole2.h>
#include <UIAutomation.h>
#include <climits>
#include <vector>
#include <cwchar>

namespace widget {
namespace {
SRWLOCK g_wbLock = SRWLOCK_INIT;
HANDLE g_wbWake; // auto-reset: wakes the lookup thread early

// Where a Windows 11 secondary taskbar's clock, widgets button and task buttons are. Its XAML has no child
// windows for them, so the same lookup thread reads them with UI Automation (the clock has AutomationId
// "SystemTrayIcon", widgets button "WidgetsButton", task buttons class "Taskbar.TaskListButtonAutomationPeer";
// found by PR #107).
// On a vertical (left / right) taskbar "left/right" below read as "top/bottom": positions run along the bar.
struct Span {
    HWND bar = nullptr;
    bool measured = false;   // UI Automation answered for this taskbar
    bool hasClock = false;   // the clock can be turned off on secondary taskbars
    int clockLeft = 0;       // screen x (y on a vertical bar)
    bool hasWidgets = false; // Widgets (weather) button on secondary taskbar
    RECT widgets{};          // bounding rectangle of WidgetsButton (screen coords)
    bool hasTasks = false;
    int tasksRight = 0; // right (bottom) edge of the last task button before the clock (screen x / y)
    bool hasFirst = false;
    int firstLeft = 0; // left edge of the leftmost Start or task button (screen x), for the far-left spot
    // Right-to-left taskbars (Arabic, Hebrew; from PR #2853): the clock sits at the left end, so the strip
    // goes right of it. clockRight is the clock area's right edge, rtlTasksLeft the left edge of the
    // nearest task button to its right (horizontal bars only).
    bool rtl = false;
    int clockRight = 0;
    bool hasRtlTasks = false;
    int rtlTasksLeft = 0;
    // Everything from Start to the last task button, along the bar (any direction), for ReadTaskbar().
    bool hasApps = false;
    int appsLo = 0, appsHi = 0;
};

bool IsVertical(const RECT& r) {
    return r.bottom - r.top > r.right - r.left;
}

// Start and end of a rectangle along a taskbar's length: x for a horizontal bar, y for a vertical one.
int Lo(const RECT& r, bool vertical) {
    return vertical ? r.top : r.left;
}

int Hi(const RECT& r, bool vertical) {
    return vertical ? r.bottom : r.right;
}

std::vector<Span> g_spans;   // guarded by g_wbLock
std::vector<HWND> g_wbExtra; // guarded by g_wbLock: taskbars another strip sits on (widget::MeasureTaskbars)

IUIAutomationCondition* StringCondition(IUIAutomation* uia, PROPERTYID prop, const wchar_t* value) {
    VARIANT v;
    VariantInit(&v);
    v.vt = VT_BSTR;
    v.bstrVal = SysAllocString(value);
    IUIAutomationCondition* c = nullptr;
    if (v.bstrVal)
        uia->CreatePropertyCondition(prop, v, &c);
    VariantClear(&v);
    return c;
}

Span MeasureSpan(IUIAutomation* uia, HWND bar) {
    Span s;
    s.bar = bar;
    RECT br{};
    IUIAutomationElement* root = nullptr;
    if (!GetWindowRect(bar, &br) || FAILED(uia->ElementFromHandle(bar, &root)) || !root)
        return s;
    s.measured = true;
    s.rtl = (GetWindowLongW(bar, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
    bool v = IsVertical(br);
    auto inBar = [&](const RECT& r) {
        return Hi(r, v) > Lo(r, v) && Lo(r, v) >= Lo(br, v) && Hi(r, v) <= Hi(br, v);
    };
    auto addTask = [&](const RECT& r) {
        if (!s.hasFirst || r.left < s.firstLeft) {
            s.firstLeft = r.left;
            s.hasFirst = true;
        }
        s.appsLo = s.hasApps ? std::min(s.appsLo, Lo(r, v)) : Lo(r, v);
        s.appsHi = s.hasApps ? std::max(s.appsHi, Hi(r, v)) : Hi(r, v);
        s.hasApps = true;
        if ((!s.hasClock || Hi(r, v) <= s.clockLeft) && (!s.hasWidgets || Hi(r, v) <= Lo(s.widgets, v)) &&
            (!s.hasTasks || Hi(r, v) > s.tasksRight)) {
            s.tasksRight = Hi(r, v);
            s.hasTasks = true;
        }
        if (s.rtl && !v && (!s.hasClock || r.left >= s.clockRight) &&
            (!s.hasWidgets || r.left >= s.widgets.right) && (!s.hasRtlTasks || r.left < s.rtlTasksLeft)) {
            s.rtlTasksLeft = r.left;
            s.hasRtlTasks = true;
        }
    };
    // Cache the properties in one traversal. Tasks may precede the tray in tree order.
    IUIAutomationCondition* filters[] = {
        StringCondition(uia, UIA_AutomationIdPropertyId, L"SystemTrayIcon"),
        StringCondition(uia, UIA_AutomationIdPropertyId, L"WidgetsButton"),
        StringCondition(uia, UIA_AutomationIdPropertyId, L"StartButton"),
        StringCondition(uia, UIA_ClassNamePropertyId, L"Taskbar.TaskListButtonAutomationPeer")};
    IUIAutomationCondition* combined = nullptr;
    IUIAutomationCacheRequest* cache = nullptr;
    IUIAutomationElementArray* matches = nullptr;
    int count = 0;
    bool ok = filters[0] && filters[1] && filters[2] && filters[3] &&
              SUCCEEDED(uia->CreateOrConditionFromNativeArray(filters, 4, &combined)) && combined &&
              SUCCEEDED(uia->CreateCacheRequest(&cache)) && cache &&
              SUCCEEDED(cache->AddProperty(UIA_AutomationIdPropertyId)) &&
              SUCCEEDED(cache->AddProperty(UIA_ClassNamePropertyId)) &&
              SUCCEEDED(cache->AddProperty(UIA_BoundingRectanglePropertyId)) &&
              SUCCEEDED(root->FindAllBuildCache(TreeScope_Descendants, combined, cache, &matches)) &&
              matches && SUCCEEDED(matches->get_Length(&count));
    const auto initial = s;
    std::vector<RECT> tasks;
    bool seenStart = false, seenWidgets = false;
    for (int i = 0; ok && i < count; ++i) {
        IUIAutomationElement* item = nullptr;
        BSTR id = nullptr, cls = nullptr;
        RECT r{};
        ok = SUCCEEDED(matches->GetElement(i, &item)) && item &&
             SUCCEEDED(item->get_CachedAutomationId(&id)) && SUCCEEDED(item->get_CachedClassName(&cls)) &&
             SUCCEEDED(item->get_CachedBoundingRectangle(&r));
        if (ok) {
            const bool inside = inBar(r);
            if (inside && id && !wcscmp(id, L"SystemTrayIcon")) {
                if (!s.hasClock || Lo(r, v) < s.clockLeft)
                    s.clockLeft = Lo(r, v);
                if (!s.hasClock || r.right > s.clockRight)
                    s.clockRight = r.right;
                s.hasClock = true;
            }
            if (!seenWidgets && id && !wcscmp(id, L"WidgetsButton")) {
                seenWidgets = true;
                if (inside) {
                    s.widgets = r;
                    s.hasWidgets = true;
                }
            }
            if (!seenStart && id && !wcscmp(id, L"StartButton")) {
                seenStart = true;
                if (inside) {
                    s.firstLeft = r.left;
                    s.hasFirst = true;
                    s.appsLo = Lo(r, v);
                    s.appsHi = Hi(r, v);
                    s.hasApps = true;
                }
            }
            if (inside && cls && !wcscmp(cls, L"Taskbar.TaskListButtonAutomationPeer"))
                tasks.push_back(r);
        }
        SysFreeString(id);
        SysFreeString(cls);
        if (item)
            item->Release();
    }
    if (matches)
        matches->Release();
    if (cache)
        cache->Release();
    if (combined)
        combined->Release();
    for (auto filter : filters)
        if (filter)
            filter->Release();
    if (ok) {
        for (const auto& r : tasks)
            addTask(r);
        root->Release();
        return s;
    }
    // Older providers may reject caching. Discard partial results before retrying.
    s = initial;
    if (IUIAutomationCondition* clock = StringCondition(uia, UIA_AutomationIdPropertyId, L"SystemTrayIcon")) {
        IUIAutomationElementArray* all = nullptr;
        int n = 0;
        if (SUCCEEDED(root->FindAll(TreeScope_Descendants, clock, &all)) && all &&
            SUCCEEDED(all->get_Length(&n)))
            for (int i = 0; i < n; i++) { // leftmost of the clock area's buttons
                IUIAutomationElement* el = nullptr;
                RECT r{};
                if (SUCCEEDED(all->GetElement(i, &el)) && el &&
                    SUCCEEDED(el->get_CurrentBoundingRectangle(&r)) && inBar(r)) {
                    if (!s.hasClock || Lo(r, v) < s.clockLeft)
                        s.clockLeft = Lo(r, v);
                    if (!s.hasClock || r.right > s.clockRight)
                        s.clockRight = r.right;
                    s.hasClock = true;
                }
                if (el)
                    el->Release();
            }
        if (all)
            all->Release();
        clock->Release();
    }
    if (IUIAutomationCondition* wbCond = StringCondition(uia, UIA_AutomationIdPropertyId, L"WidgetsButton")) {
        IUIAutomationElement* wbEl = nullptr;
        RECT r{};
        if (SUCCEEDED(root->FindFirst(TreeScope_Descendants, wbCond, &wbEl)) && wbEl &&
            SUCCEEDED(wbEl->get_CurrentBoundingRectangle(&r)) && inBar(r)) {
            s.widgets = r;
            s.hasWidgets = true;
        }
        if (wbEl)
            wbEl->Release();
        wbCond->Release();
    }
    if (IUIAutomationCondition* task =
            StringCondition(uia, UIA_ClassNamePropertyId, L"Taskbar.TaskListButtonAutomationPeer")) {
        IUIAutomationElementArray* all = nullptr;
        int n = 0;
        if (SUCCEEDED(root->FindAll(TreeScope_Descendants, task, &all)) && all &&
            SUCCEEDED(all->get_Length(&n)))
            for (int i = 0; i < n; i++) {
                IUIAutomationElement* el = nullptr;
                RECT r{};
                if (SUCCEEDED(all->GetElement(i, &el)) && el &&
                    SUCCEEDED(el->get_CurrentBoundingRectangle(&r)) && inBar(r)) {
                    addTask(r);
                }
                if (el)
                    el->Release();
            }
        if (all)
            all->Release();
        task->Release();
    }
    if (IUIAutomationCondition* start = StringCondition(uia, UIA_AutomationIdPropertyId, L"StartButton")) {
        IUIAutomationElement* el = nullptr;
        RECT r{};
        if (SUCCEEDED(root->FindFirst(TreeScope_Descendants, start, &el)) && el &&
            SUCCEEDED(el->get_CurrentBoundingRectangle(&r)) && inBar(r)) {
            if (!s.hasFirst || r.left < s.firstLeft) {
                s.firstLeft = r.left;
                s.hasFirst = true;
            }
            s.appsLo = s.hasApps ? std::min(s.appsLo, Lo(r, v)) : Lo(r, v);
            s.appsHi = s.hasApps ? std::max(s.appsHi, Hi(r, v)) : Hi(r, v);
            s.hasApps = true;
        }
        if (el)
            el->Release();
        start->Release();
    }
    root->Release();
    return s;
}

bool IsXamlTaskbar(HWND bar) {
    return FindWindowExW(bar, nullptr, L"Windows.UI.Composition.DesktopWindowContentBridge", nullptr) !=
           nullptr;
}

// The UI thread publishes the complete set of bars used by MusicBar.
bool stopping = false;

DWORD WINAPI LookupThread(LPVOID) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IUIAutomation* uia = nullptr;
    DWORD wait = INFINITE;
    while (WaitForSingleObject(g_wbWake, wait) != WAIT_FAILED) {
        AcquireSRWLockShared(&g_wbLock);
        const bool stop = stopping;
        auto bars = g_wbExtra;
        ReleaseSRWLockShared(&g_wbLock);
        if (stop)
            break;
        if (bars.empty()) {
            wait = INFINITE;
            continue;
        }
        if (!uia && SUCCEEDED(init))
            CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation),
                             (void**)&uia);
        std::vector<Span> spans;
        for (HWND bar : bars)
            if (uia && IsWindow(bar) && IsXamlTaskbar(bar) &&
                std::none_of(spans.begin(), spans.end(), [bar](const Span& s) { return s.bar == bar; }))
                spans.push_back(MeasureSpan(uia, bar));
        AcquireSRWLockExclusive(&g_wbLock);
        if (bars == g_wbExtra)
            g_spans = std::move(spans);
        ReleaseSRWLockExclusive(&g_wbLock);
        wait = 2000;
    }
    if (uia)
        uia->Release();
    if (SUCCEEDED(init))
        CoUninitialize();
    return 0;
}

HANDLE lookupThread = nullptr;
}

void MeasureTaskbars(const std::vector<HWND>& bars) {
    AcquireSRWLockExclusive(&g_wbLock);
    bool changed = g_wbExtra != bars;
    g_wbExtra = bars;
    if (bars.empty())
        g_spans.clear();
    ReleaseSRWLockExclusive(&g_wbLock);
    if (!bars.empty() && !lookupThread) {
        g_wbWake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!g_wbWake)
            return;
        lookupThread = CreateThread(nullptr, 0, LookupThread, nullptr, 0, nullptr);
        if (!lookupThread) {
            CloseHandle(g_wbWake);
            g_wbWake = nullptr;
            return;
        }
        changed = true;
    }
    if (changed && g_wbWake)
        SetEvent(g_wbWake);
}

void StopLookup() {
    if (!lookupThread)
        return;
    AcquireSRWLockExclusive(&g_wbLock);
    stopping = true;
    ReleaseSRWLockExclusive(&g_wbLock);
    SetEvent(g_wbWake);
    WaitForSingleObject(lookupThread, INFINITE);
    CloseHandle(lookupThread);
    CloseHandle(g_wbWake);
    lookupThread = g_wbWake = nullptr;
}

bool CoveredByOthers(HWND w) {
    const DWORD self = GetCurrentProcessId();
    for (HWND above = GetWindow(w, GW_HWNDPREV); above; above = GetWindow(above, GW_HWNDPREV)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(above, &pid);
        if (pid != self) {
            wchar_t name[96]{};
            GetClassNameW(above, name, 96);
            if (wcscmp(name, L"WirelessBatteryWidget") && wcscmp(name, L"WirelessBatteryNowPlaying"))
                return true;
        }
    }
    return false;
}

bool ReadBar(HWND bar, strip_place::Taskbar& out, bool withStrips) {
    RECT br{};
    if (!bar || !IsWindow(bar) || !IsWindowVisible(bar) || !GetWindowRect(bar, &br) || br.right <= br.left ||
        br.bottom <= br.top)
        return false;
    auto conv = [](const RECT& r) { return strip_place::Rect{r.left, r.top, r.right, r.bottom}; };
    out = strip_place::Taskbar{};
    out.bar = conv(br);
    const bool v = out.vertical = IsVertical(br);
    out.rtl = !v && (GetWindowLongW(bar, GWL_EXSTYLE) & WS_EX_LAYOUTRTL) != 0;
    // The far end of the bar from `at` on (the clock / notification area and everything after it).
    auto trayFrom = [&](int at) {
        out.hasTray = true;
        out.tray = v         ? strip_place::Rect{br.left, at, br.right, br.bottom}
                   : out.rtl ? strip_place::Rect{br.left, br.top, at, br.bottom}
                             : strip_place::Rect{at, br.top, br.right, br.bottom};
    };
    const UINT dpi = GetDpiForWindow(bar);
    const int endInset = MulDiv(8, dpi ? (int)dpi : 96, 96);
    const int barEnd = v ? br.bottom - endInset : out.rtl ? br.left + endInset : br.right - endInset;
    // The notification area: a real window on the main taskbar (and on StartAllBack's secondary ones).
    HWND tray = FindWindowExW(bar, nullptr, L"TrayNotifyWnd", nullptr);
    RECT tr{};
    if (tray && IsWindowVisible(tray) && GetWindowRect(tray, &tr) && tr.right > tr.left &&
        tr.bottom > tr.top) {
        out.hasTray = true;
        out.tray = conv(tr);
    } else if (!IsXamlTaskbar(
                   bar)) { // Windows 10 secondary taskbar: the clock is a child window (absent when off)
        HWND clock = FindWindowExW(bar, nullptr, L"ClockButton", nullptr);
        RECT cr{};
        trayFrom(clock && IsWindowVisible(clock) && GetWindowRect(clock, &cr) ? (v         ? cr.top
                                                                                 : out.rtl ? cr.right
                                                                                           : cr.left)
                                                                              : barEnd);
    }
    // Windows 11 keeps its buttons in XAML: the lookup thread's last UI Automation reading (none on Windows 10,
    // where the task buttons are not known and "after the apps" falls back to next to the levels).
    AcquireSRWLockShared(&g_wbLock);
    for (const auto& s : g_spans)
        if (s.bar == bar && s.measured) {
            if (!out.hasTray)
                trayFrom(!s.hasClock ? barEnd : out.rtl ? s.clockRight : s.clockLeft);
            if (s.hasApps) {
                out.hasApps = true;
                out.apps = v ? strip_place::Rect{br.left, s.appsLo, br.right, s.appsHi}
                             : strip_place::Rect{s.appsLo, br.top, s.appsHi, br.bottom};
            }
            if (s.hasWidgets)
                out.others.push_back(conv(s.widgets));
        }
    ReleaseSRWLockShared(&g_wbLock);
    // Windows 10 News and Interests / weather, next to the tray.
    for (const wchar_t* cls : {L"ShellFeedsTaskbarViewWindow", L"DynamicContent2"}) {
        HWND feeds = FindWindowExW(bar, nullptr, cls, nullptr);
        RECT fr{};
        if (feeds && IsWindowVisible(feeds) && GetWindowRect(feeds, &fr) && fr.right > fr.left)
            out.others.push_back(conv(fr));
    }
    // Windows 10's Start button is a window of its own (Windows 11's is in the apps measured above).
    if (!IsXamlTaskbar(bar)) {
        HWND start = FindWindowExW(bar, nullptr, L"Start", nullptr);
        RECT sr{};
        if (start && IsWindowVisible(start) && GetWindowRect(start, &sr) && sr.right > sr.left)
            out.others.push_back(conv(sr));
    }
    // The battery strip (or its copy on this monitor's taskbar), and other apps' widgets while "Make room" is on.
    if (withStrips)
        for (auto cls : {L"WirelessBatteryWidget", L"WirelessBatteryNowPlaying"}) {
            for (HWND c = FindWindowExW(bar, nullptr, cls, nullptr); c;
                 c = FindWindowExW(bar, c, cls, nullptr)) {
                RECT r{};
                if (IsWindowVisible(c) && GetWindowRect(c, &r))
                    out.others.push_back(conv(r));
            }
        }
    return !IsXamlTaskbar(bar) || out.hasApps;
}

bool ReadTaskbar(HWND bar, strip_place::Taskbar& out) {
    return ReadBar(bar, out, true);
}

std::wstring MonitorIdOf(HMONITOR m) {
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    return GetMonitorInfoW(m, &info) ? info.szDevice : L"";
}

std::wstring TaskbarMonitorId(HWND b) {
    return MonitorIdOf(MonitorFromWindow(b, MONITOR_DEFAULTTONEAREST));
}

int FindMonitor(const std::vector<std::wstring>& ids, const std::wstring& key) {
    for (size_t i = 0; i < ids.size(); ++i)
        if (ids[i] == key)
            return int(i);
    return -1;
}

std::vector<HWND> OtherTaskbars() {
    std::vector<HWND> bars;
    for (HWND b = nullptr; (b = FindWindowExW(nullptr, b, L"Shell_SecondaryTrayWnd", nullptr));)
        bars.push_back(b);
    return bars;
}

// Keep the full device path as the persistent key, expose only its number.
std::wstring MonitorNumber(const std::wstring& name, size_t fallback) {
    const auto last = name.find_last_not_of(L"0123456789");
    if (last != std::wstring::npos && last + 1 < name.size())
        return name.substr(last + 1);
    return std::to_wstring(fallback);
}

std::vector<MonitorOption> OtherMonitors() {
    std::vector<MonitorOption> result;
    for (auto b : OtherTaskbars()) {
        auto name = TaskbarMonitorId(b);
        if (!name.empty())
            result.push_back({name, MonitorNumber(name, result.size() + 2)});
    }
    return result;
}
}
