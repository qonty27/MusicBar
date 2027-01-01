#include "resource_ids.h"
#pragma once
#include "hub/ui_theme.h"
#include <dwmapi.h>
#include <uxtheme.h>
#include <algorithm>
#pragma comment(lib, "uxtheme.lib")

namespace musicbar::dialogs {
struct Skin {
    int resource;
    bool dark;
    HBRUSH field = nullptr;

    kui::Tok colors() const {
        return kui::theme::palette();
    }

    void theme(HWND h) {
        dark = true;
        if (field)
            DeleteObject(field);
        const auto t = colors();
        field = CreateSolidBrush(kui::Ref(t.field));
        BOOL enabled = dark;
        DWORD corner = 2;
        COLORREF bar = kui::Ref(t.win);
        DwmSetWindowAttribute(h, 20, &enabled, sizeof(enabled));
        DwmSetWindowAttribute(h, 33, &corner, sizeof(corner));
        DwmSetWindowAttribute(h, 35, &bar, sizeof(bar));
    }

    ~Skin() {
        if (field)
            DeleteObject(field);
    }
};

inline bool edit(int id) {
    return id == IDC_MB_TOKEN || id == IDC_MB_DAYS || id == IDC_MB_SCROLL;
}

inline bool shortcut(int id) {
    return id >= IDC_MB_KEY0 && id <= IDC_MB_KEY8;
}

inline std::wstring keyText(HWND h) {
    WORD key = WORD(SendMessageW(h, HKM_GETHOTKEY, 0, 0));
    std::wstring text;
    BYTE mods = HIBYTE(key);
    if (mods & HOTKEYF_CONTROL)
        text += L"Ctrl + ";
    if (mods & HOTKEYF_ALT)
        text += L"Alt + ";
    if (mods & HOTKEYF_SHIFT)
        text += L"Shift + ";
    if (LOBYTE(key)) {
        wchar_t name[80]{};
        UINT scan = MapVirtualKeyW(LOBYTE(key), MAPVK_VK_TO_VSC);
        if (GetKeyNameTextW(LONG((scan << 16) | ((mods & HOTKEYF_EXT) ? 1u << 24 : 0u)), name, 80) > 0)
            text += name;
        else
            text += std::to_wstring(LOBYTE(key));
    }
    return text;
}

inline void drawControl(HWND h, HDC dc, Skin& skin) {
    RECT rc{};
    GetClientRect(h, &rc);
    if (rc.right < 1 || rc.bottom < 1)
        return;
    float k = GetDpiForWindow(h) / 96.f;
    kui::Canvas c(rc.right, rc.bottom, k);
    float w = rc.right / k, height = rc.bottom / k;
    const auto& t = skin.colors();
    int id = GetDlgCtrlID(h);
    c.Clear(skin.resource == IDD_MB_CENTER ? t.panel : t.win);
    bool focus = GetFocus() == h, hover = GetPropW(h, L"MB.Hover") != nullptr;
    bool enabled = IsWindowEnabled(h) != FALSE;
    if (shortcut(id)) {
        auto label = keyText(h);
        c.Box(0, 0, w, height, kui::theme::controlRadius, t.field);
        c.Ring(0, 0, w, height, kui::theme::controlRadius, focus ? 1.6f : 1.f,
               focus   ? t.acc
               : hover ? t.sub
                       : t.line);
        if (label.empty())
            label = focus ? ui18::PressKeys() : ui18::NotAssigned();
        c.Text(label, 10, 0, w - 20, height, 13, 500,
               LOWORD(SendMessageW(h, HKM_GETHOTKEY, 0, 0)) ? t.fg : t.sub);
    } else {
        wchar_t buf[512]{};
        GetWindowTextW(h, buf, 512);
        if (id == IDC_MB_CLOSE) {
            if (hover)
                c.Box(0, 0, w, height, 8, kui::Fade(t.fg, .09f));
            c.Line(w / 2 - 4, height / 2 - 4, w / 2 + 4, height / 2 + 4, 1.5f, hover ? t.fg : t.sub);
            c.Line(w / 2 + 4, height / 2 - 4, w / 2 - 4, height / 2 + 4, 1.5f, hover ? t.fg : t.sub);
            if (focus)
                c.Ring(0, 0, w, height, 8, 1, t.acc);
        } else if (id >= 200) {
            bool title = id == IDC_MB_TITLE;
            bool hint = id == IDC_MB_HELP || id == IDC_MB_WARNING || id == IDC_MB_LABEL;
            auto align = kui::Left;
            if (id == IDC_MB_MESSAGE || (hint && height > 30)) {
                float lines = c.Para(buf, 0, 0, w, 13, 17, 400, 0, align);
                c.Para(buf, 0, (std::max)(0.f, (height - lines) / 2), w, 13, 17, 400, hint ? t.sub : t.fg,
                       align);
            } else
                c.Text(buf, 0, 0, w, height,
                       title  ? 19.f
                       : hint ? 13.f
                              : 14.f,
                       title  ? 700
                       : hint ? 400
                              : 500,
                       hint ? t.sub : t.fg, align);
        } else {
            bool pressed = (SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
            {
                bool primary = id == IDOK || id == IDYES ||
                               (skin.resource == IDD_MB_PROMPT && id == IDCANCEL &&
                                !IsWindowVisible(GetDlgItem(GetParent(h), IDYES)));
                bool quiet = id == IDC_MB_BROWSER;
                auto bg = id == IDYES ? t.badF
                          : primary   ? t.pri
                          : quiet     ? kui::Mix(t.win, t.acc, .105f)
                                      : t.btn;
                auto ink = primary ? t.priFg : quiet ? t.acc : t.fg;
                if (hover || pressed)
                    bg = kui::Mix(bg, ink, pressed ? .23f : .11f);
                c.Box(0, 0, w, height, 9, bg);
                if (!primary && !quiet)
                    c.Ring(0, 0, w, height, 9, 1, t.line);
                c.Text(buf, 4, 0, w - 8, height, (id == IDC_MB_MINUS || id == IDC_MB_PLUS) ? 20.f : 14.f,
                       primary ? 600 : 500, enabled ? ink : t.off, kui::Center, kui::Body);
            }
            if (focus && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS))
                c.Ring(1, 1, w - 2, height - 2, kui::theme::controlRadius, 1.25f, t.acc);
        }
    }
    c.Blit(dc, 0, 0);
}

inline LRESULT CALLBACK child(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto& skin = *reinterpret_cast<Skin*>(data);
    int id = GetDlgCtrlID(h);
    if (m == WM_NCDESTROY) {
        RemovePropW(h, L"MB.Hover");
        RemoveWindowSubclass(h, child, 1);
        return DefSubclassProc(h, m, w, l);
    }
    // The common hotkey control paints a sunken non-client frame of its own.
    if (shortcut(id) && (m == WM_NCCALCSIZE || m == WM_NCPAINT))
        return 0;
    if (edit(id)) {
        if (m == WM_SETFOCUS || m == WM_KILLFOCUS)
            InvalidateRect(GetParent(h), nullptr, FALSE);
        return DefSubclassProc(h, m, w, l);
    }
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT || m == WM_PRINTCLIENT) {
        PAINTSTRUCT ps{};
        HDC dc = m == WM_PAINT ? BeginPaint(h, &ps) : reinterpret_cast<HDC>(w);
        if (dc)
            drawControl(h, dc, skin);
        if (m == WM_PAINT)
            EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_MOUSEMOVE && !GetPropW(h, L"MB.Hover")) {
        SetPropW(h, L"MB.Hover", reinterpret_cast<HANDLE>(1));
        TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        InvalidateRect(h, nullptr, FALSE);
    }
    if (m == WM_MOUSELEAVE) {
        RemovePropW(h, L"MB.Hover");
        InvalidateRect(h, nullptr, FALSE);
    }
    auto result = DefSubclassProc(h, m, w, l);
    if (!IsWindow(h))
        return result;
    if (m == WM_SETFOCUS && shortcut(id))
        HideCaret(h);
    if (m == WM_UPDATEUISTATE || m == WM_SETFOCUS || m == WM_KILLFOCUS || m == WM_ENABLE || m == WM_SETTEXT ||
        m == WM_KEYDOWN || m == WM_KEYUP || m == WM_SYSKEYDOWN || m == WM_SYSKEYUP || m == WM_LBUTTONDOWN ||
        m == WM_LBUTTONUP || m == BM_SETCHECK || m == BM_SETSTATE || m == HKM_SETHOTKEY ||
        m == WM_CAPTURECHANGED)
        InvalidateRect(h, nullptr, FALSE);
    return result;
}

inline void background(HWND h, HDC dc, Skin& skin) {
    RECT r{};
    GetClientRect(h, &r);
    if (!r.right || !r.bottom)
        return;
    float k = GetDpiForWindow(h) / 96.f;
    kui::Canvas c(r.right, r.bottom, k);
    if (!c.px)
        return;
    const auto t = skin.colors();
    c.Clear(t.win);
    // The accent stays in the header, separate from fields and action buttons.
    const float width = r.right / k;
    if (!kui::theme::minimal) {
        for (int y = 0; y < std::min(r.bottom, LONG(c.P(50))); ++y) {
            float q = 1.f - y / (50.f * k);
            for (int x = 0; x < r.right; ++x) {
                float u = 1.f - x / float(r.right);
                c.px[y * c.w + x] = kui::Mix(t.win, t.acc, q * q * u * u * .003f * kui::theme::glowPercent);
            }
        }
    }
    c.Hicon(appIcon(c.P(22)), 22, 14, 22);
    c.Text(L"MusicBar", 51, 11, width - 110, 28, 14, 600, t.fg);
    c.Ring(0, 0, width, r.bottom / k, 9, 1, kui::Fade(t.fg, .11f));
    for (int id : {IDC_MB_TOKEN, IDC_MB_DAYS, IDC_MB_SCROLL}) {
        HWND field = GetDlgItem(h, id);
        if (!field || !(GetWindowLongPtrW(field, GWL_STYLE) & WS_VISIBLE))
            continue;
        RECT box{};
        GetWindowRect(field, &box);
        MapWindowPoints(nullptr, h, reinterpret_cast<POINT*>(&box), 2);
        float x = box.left / k - 8, y = box.top / k - 6, w = (box.right - box.left) / k + 16,
              bh = (box.bottom - box.top) / k + 12;
        c.Box(x, y, w, bh, kui::theme::controlRadius, t.field);
        c.Ring(x, y, w, bh, kui::theme::controlRadius, 1.4f, GetFocus() == field ? t.acc : t.line);
    }
    c.Blit(dc, 0, 0);
}

inline LRESULT CALLBACK parent(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data) {
    auto* skin = reinterpret_cast<Skin*>(data);
    if (m == WM_NCDESTROY) {
        RemoveWindowSubclass(h, parent, 1);
        auto result = DefSubclassProc(h, m, w, l);
        delete skin;
        return result;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDC_MB_CLOSE && HIWORD(w) == BN_CLICKED) {
        SendMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    }
    if (m == WM_COMMAND && HIWORD(w) == BN_CLICKED && skin->resource == IDD_MB_DAYS &&
        (LOWORD(w) == IDC_MB_MINUS || LOWORD(w) == IDC_MB_PLUS)) {
        int n = int(GetDlgItemInt(h, IDC_MB_DAYS, nullptr, FALSE));
        SetDlgItemInt(h, IDC_MB_DAYS, std::clamp(n + (LOWORD(w) == IDC_MB_MINUS ? -1 : 1), 1, 3650), FALSE);
        return 0;
    }
    if (m == WM_LBUTTONDOWN && HIWORD(l) < MulDiv(42, int(GetDpiForWindow(h)), 96)) {
        SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, GetMessagePos());
        return 0;
    }
    if (m == WM_ERASEBKGND)
        return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(h, &ps);
        background(h, dc, *skin);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORSTATIC) {
        SetBkColor(reinterpret_cast<HDC>(w), kui::Ref(skin->colors().field));
        SetTextColor(reinterpret_cast<HDC>(w), kui::Ref(skin->colors().fg));
        return reinterpret_cast<LRESULT>(skin->field);
    }
    if (m == WM_THEMECHANGED || m == WM_SETTINGCHANGE) {
        skin->theme(h);
        RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    return DefSubclassProc(h, m, w, l);
}

inline void attach(HWND h, int resource) {
    SetWindowTextW(h, L"MusicBar");
    SetDlgItemTextW(h, IDC_MB_CLOSE, ui18::CloseDialog());
    switch (resource) {
    case IDD_MB_ACCOUNT:
        SetWindowTextW(h, ui18::SignInTitle());
        SetDlgItemTextW(h, IDC_MB_TITLE, ui18::ConnectYandexMusic());
        SetDlgItemTextW(h, IDC_MB_HELP, ui18::RedirectHelp());
        SetDlgItemTextW(h, IDC_MB_BROWSER, ui18::OpenYandexInBrowser());
        SetDlgItemTextW(h, IDC_MB_LABEL, ui18::RedirectUrlOrToken());
        SetDlgItemTextW(h, IDC_MB_WARNING, ui18::TokenWarning());
        SetDlgItemTextW(h, IDOK, ui18::Connect());
        SetDlgItemTextW(h, IDCANCEL, ui18::Cancel());
        break;
    case IDD_MB_DAYS:
        SetWindowTextW(h, ui18::MusicbarTemporaryDislike());
        SetDlgItemTextW(h, IDC_MB_TITLE, ui18::SnoozeTrack());
        SetDlgItemTextW(h, IDC_MB_LABEL, ui18::DurationRange());
        SetDlgItemTextW(h, IDOK, ui18::Apply());
        SetDlgItemTextW(h, IDCANCEL, ui18::Cancel());
        break;
    case IDD_MB_PROMPT:
        SetDlgItemTextW(h, IDYES, ui18::Delete());
        SetDlgItemTextW(h, IDCANCEL, ui18::Ok());
        break;
    }
    windowIcons(h);
    HIGHCONTRASTW hc{sizeof(hc)};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON))
        return;
    auto* skin = new Skin{resource, false};
    if (!SetWindowSubclass(h, parent, 1, reinterpret_cast<DWORD_PTR>(skin))) {
        delete skin;
        return;
    }
    skin->theme(h);
    SetWindowLongPtrW(h, GWL_STYLE, GetWindowLongPtrW(h, GWL_STYLE) | WS_CLIPCHILDREN);
    for (HWND ctl = GetWindow(h, GW_CHILD); ctl; ctl = GetWindow(ctl, GW_HWNDNEXT)) {
        int id = GetDlgCtrlID(ctl);
        if (!SetWindowSubclass(ctl, child, 1, reinterpret_cast<DWORD_PTR>(skin)))
            continue;
        if (edit(id) || shortcut(id)) {
            SetWindowLongPtrW(ctl, GWL_EXSTYLE,
                              GetWindowLongPtrW(ctl, GWL_EXSTYLE) & ~(WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
            SetWindowLongPtrW(ctl, GWL_STYLE, GetWindowLongPtrW(ctl, GWL_STYLE) & ~WS_BORDER);
            if (edit(id))
                SetWindowTheme(ctl, skin->dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
            SetWindowPos(ctl, nullptr, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    }
}
}

namespace musicbar::dialogs {
inline INT_PTR CALLBACK syncProc(HWND h, UINT m, WPARAM w, LPARAM) {
    if (m == WM_INITDIALOG) {
        attach(h, IDD_MB_SYNC);
        SetDlgItemTextW(h, IDC_MB_TITLE, ui18::LinkedLaunch());
        SetDlgItemTextW(h, IDC_MB_LABEL, ui18::SyncDescription());
        SetDlgItemTextW(h, IDOK, ui18::SyncEnable());
        SetDlgItemTextW(h, IDCANCEL, ui18::SyncLater());
        SetFocus(GetDlgItem(h, IDCANCEL));
        return FALSE;
    }
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDOK) {
        EndDialog(h, IDOK);
        return TRUE;
    }
    return FALSE;
}

inline INT_PTR syncPrompt(HWND h) {
    return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_MB_SYNC), h, syncProc, 0);
}

struct Prompt {
    const wchar_t* text;
    const wchar_t* title;
    bool confirm;
};

inline INT_PTR CALLBACK promptProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_INITDIALOG) {
        auto& p = *reinterpret_cast<const Prompt*>(l);
        attach(h, IDD_MB_PROMPT);
        SetWindowTextW(h, p.title);
        // Keep short prompts on the canvas. Long or multiline text needs native
        // wrapping, selection and keyboard scrolling without the canvas buffer limit.
        std::wstring body = p.text;
        RECT row{16, 104, p.confirm ? 129 : 250, 129};
        MapDialogRect(h, &row);
        int extra = 0;
        size_t word = 0;
        for (auto ch : body) {
            word = ch == L' ' ? 0 : word + 1;
            if (word > 30)
                break;
        }
        if (word > 30 || body.size() > 100 || body.find_first_of(L"\r\n") != std::wstring::npos) {
            std::wstring lines;
            for (size_t i = 0; i < body.size(); ++i) {
                if (body[i] == L'\r' || body[i] == L'\n') {
                    if (body[i] == L'\r' && i + 1 < body.size() && body[i + 1] == L'\n')
                        ++i;
                    lines += L"\r\n";
                } else
                    lines += body[i];
            }
            ShowWindow(GetDlgItem(h, IDC_MB_MESSAGE), SW_HIDE);
            HWND box = GetDlgItem(h, IDC_MB_SCROLL);
            SetWindowTextW(box, lines.c_str());
            RECT bounds{16, 34, 250, 92};
            MapDialogRect(h, &bounds);
            RECT frame{};
            GetWindowRect(h, &frame);
            MONITORINFO mi{sizeof(mi)};
            if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) {
                int room = mi.rcWork.bottom - mi.rcWork.top - (frame.bottom - frame.top);
                int count = int(SendMessageW(box, EM_GETLINECOUNT, 0, 0));
                int line = MulDiv(20, int(GetDpiForWindow(h)), 96);
                extra =
                    std::clamp((std::min)(count, 14) * line - static_cast<int>(bounds.bottom - bounds.top), 0,
                               (std::max)(0, room));
                if (extra) {
                    int top = std::clamp(int(frame.top) - extra / 2, int(mi.rcWork.top),
                                         int(mi.rcWork.bottom - frame.bottom + frame.top) - extra);
                    SetWindowPos(h, nullptr, frame.left, top, frame.right - frame.left,
                                 frame.bottom - frame.top + extra, SWP_NOZORDER | SWP_NOACTIVATE);
                }
            }
            MoveWindow(box, bounds.left, bounds.top, bounds.right - bounds.left,
                       bounds.bottom - bounds.top + extra, FALSE);
            ShowWindow(box, SW_SHOWNA);
        } else
            SetDlgItemTextW(h, IDC_MB_MESSAGE, p.text);
        if (p.confirm) {
            SetDlgItemTextW(h, IDCANCEL, ui18::Cancel());
            RECT yes{137, 104, 250, 129};
            MapDialogRect(h, &yes);
            MoveWindow(GetDlgItem(h, IDYES), yes.left, yes.top + extra, yes.right - yes.left,
                       yes.bottom - yes.top, TRUE);
        } else
            ShowWindow(GetDlgItem(h, IDYES), SW_HIDE);
        MoveWindow(GetDlgItem(h, IDCANCEL), row.left, row.top + extra, row.right - row.left,
                   row.bottom - row.top, TRUE);
        SetFocus(GetDlgItem(h, IDCANCEL));
        return FALSE;
    }
    if (m == WM_CLOSE || (m == WM_COMMAND && (LOWORD(w) == IDCANCEL || LOWORD(w) == IDOK))) {
        EndDialog(h, IDCANCEL);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDYES) {
        EndDialog(h, IDYES);
        return TRUE;
    }
    return FALSE;
}

inline int message(HWND h, const wchar_t* text, const wchar_t* title, UINT flags) {
    bool confirm = (flags & MB_TYPEMASK) == MB_YESNO;
    if (!text)
        text = L"";
    Prompt p{text, title, confirm};
    auto rc = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_MB_PROMPT), h, promptProc,
                              reinterpret_cast<LPARAM>(&p));
    if (rc == -1)
        return MessageBoxW(h, text, title, flags);
    return confirm ? (rc == IDYES ? IDYES : IDNO) : IDOK;
}
}
