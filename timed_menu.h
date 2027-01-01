#include "resource_ids.h"
#pragma once

namespace musicbar {
INT_PTR CALLBACK daysProc(HWND h, UINT m, WPARAM w, LPARAM) {
    if (m == WM_INITDIALOG) {
        musicbar::dialogs::attach(h, IDD_MB_DAYS);

        SendDlgItemMessageW(h, IDC_MB_DAYS, EM_SETLIMITTEXT, 4, 0);
        SetDlgItemInt(h, IDC_MB_DAYS, 30, FALSE);
        return TRUE;
    }
    if (m == WM_COMMAND && LOWORD(w) == IDOK) {
        BOOL valid = FALSE;
        UINT days = GetDlgItemInt(h, IDC_MB_DAYS, &valid, FALSE);
        if (valid && days >= 1 && days <= 3650)
            EndDialog(h, days);
        else
            MessageBeep(MB_ICONWARNING);
        return TRUE;
    }
    if (m == WM_CLOSE || (m == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
        EndDialog(h, 0);
        return TRUE;
    }
    return FALSE;
}

void dislikeMenu() {
    auto song = currentSong();
    auto uid = user;
    if (song.title.empty() || uid.empty()) {
        notify(uid.empty() ? ui18::SignInToYandex() : ui18::NoTrack());
        return;
    }
    bool theme = light();
    ApplyMenuTheme(theme);
    MenuIcons icons;
    loadStudio(icons.look);
    icons.look.compact = true;
    auto m = CreatePopupMenu();

    struct Option {
        int interval;
        const wchar_t* label;
    };

    const Option options[] = {{1, ui18::Duration1Day()},    {3, ui18::Duration3Days()},
                              {7, ui18::Duration1Week()},   {14, ui18::Duration2Weeks()},
                              {-1, ui18::Duration1Month()}, {-3, ui18::Duration3Months()},
                              {-6, ui18::Duration6Months()}};
    int i = 0;
    for (auto& option : options) {
        AppendMenuW(m, MF_STRING, ++i, option.label);
        icons.command(i, "dot");
    }
    AppendMenuW(m, MF_STRING, 8, ui18::CustomDuration());
    icons.command(8, "dot");
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 9, ui18::Forever());
    icons.command(9, "dot");
    int choice = showPopup(m, icons);
    if (!choice)
        return;
    int interval = 0;
    if (choice == 8) {
        auto days =
            DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_MB_DAYS), owner, daysProc, 0);
        if (days < 1)
            return;
        interval = int(days);
    } else if (choice <= i)
        interval = options[choice - 1].interval;
    if (uid != user || !same(song, currentSong())) {
        notify(ui18::TrackOrAccountChanged());
        return;
    }
    launch(Job::Timed, false, interval);
}

inline wstring timeLeft(mb::timed::Seconds until, mb::timed::Seconds now) {
    if (until <= now)
        return ui18::PendingRemoval();
    auto hours = 1 + (until - now - 1) / 3600;
    return hours < 24 ? std::to_wstring(hours) + ui18::HoursSuffix()
                      : std::to_wstring((hours + 23) / 24) + ui18::DaysSuffix();
}

struct TimersMenu {
    wstring uid = user;
    std::vector<wstring> ids;

    void append(HMENU m, MenuIcons& icons) {
        if (uid.empty())
            return;
        mb::timed::Entries entries;
        try {
            entries = mb::timed::read(uid);
        } catch (...) {
            return;
        }
        if (entries.empty())
            return;
        auto sub = CreatePopupMenu();
        AppendMenuW(sub, MF_GRAYED, 0, ui18::SelectATrackToRemoveThe());
        AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
        const auto now = mb::timed::now();
        for (const auto& id : mb::timed::orderedIds(entries)) {
            const auto& e = entries.at(id);
            if (ids.size() >= IDM_MB_PLAYLIST - IDM_MB_TIMER)
                break;
            const auto left = timeLeft(e.until, now);
            auto label = mb::menuText(e.title) + L" · " + left;
            AppendMenuW(sub, MF_STRING | (busy ? MF_GRAYED : 0), IDM_MB_TIMER + ids.size(), label.c_str());
            ids.push_back(id);
        }
        AppendMenuW(m, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), ui18::TemporaryDislikes());
        icons.last(m, "moon");
    }

    void select(int choice) {
        if (uid != user || choice < IDM_MB_TIMER || size_t(choice - IDM_MB_TIMER) >= ids.size())
            return;
        expireTimers(ids[choice - IDM_MB_TIMER]);
    }
};
}
