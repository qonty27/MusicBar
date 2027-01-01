#pragma once
#include <cstdint>
#include <atomic>
#include <string_view>

namespace browser_audio {
inline bool browser(std::wstring_view exe) {
    for (auto name : {L"chrome", L"msedge", L"firefox", L"browser", L"yandex", L"brave", L"opera",
                      L"opera_gx", L"vivaldi", L"waterfox", L"librewolf", L"zen", L"chromium"})
        if (exe == name)
            return true;
    return false;
}

inline constexpr int delays[] = {1, 2, 3, 5, 7, 10, 15, 20, 30, 60};
inline constexpr int defaultSeconds = 5;
inline std::atomic<int> pauseSeconds{defaultSeconds}, resumeSeconds{defaultSeconds};

inline int delaySetting(std::wstring_view value) {
    int n = 0;
    for (auto c : value) {
        if (c < L'0' || c > L'9' || n > 60)
            return defaultSeconds;
        n = n * 10 + (c - L'0');
    }
    for (int seconds : delays)
        if (seconds == n)
            return seconds;
    return defaultSeconds;
}
enum class Edge { None, Pause, Resume };
inline std::atomic_bool retryPause{false};

struct Detector {
    using Time = std::uint64_t;
    Time first = 0, last = 0;
    bool tracking = false, paused = false;
    int retries = 0;
    Time retryAt = 0;

    void retry(Time now) {
        if (paused && retries < 2) {
            ++retries;
            retryAt = now + 1000;
        }
    }

    Edge sample(Time now, bool audible, Time pauseMs = defaultSeconds * 1000,
                Time resumeMs = defaultSeconds * 1000) {
        if (audible) {
            if (!tracking || now - last > 500)
                first = now;
            tracking = true;
            last = now;
            if (!paused && now - first >= pauseMs) {
                paused = true;
                retries = 0;
                return Edge::Pause;
            }
            if (paused && retryAt && now >= retryAt && now - first >= pauseMs) {
                retryAt = 0;
                return Edge::Pause;
            }
        } else if (tracking && now - last >= resumeMs) {
            tracking = false;
            retryAt = 0;
            if (paused) {
                paused = false;
                return Edge::Resume;
            }
        }
        return Edge::None;
    }
};
}

namespace browser_audio {
enum class Request { None, Pause, Play };

inline Request decide(bool resume, bool owned, int status, bool sameTrack) {
    if (!resume && status == 4)
        return Request::Pause;
    if (resume && owned && status == 5 && sameTrack)
        return Request::Play;
    return Request::None;
}
}

namespace browser_audio {
// A completed pause request can precede the player's playback-status event.
struct PauseState {
    enum class Phase { Idle, Waiting, Confirmed };
    Phase phase = Phase::Idle;
    std::uint64_t deadline = 0;

    void begin(std::uint64_t now) {
        phase = Phase::Waiting;
        deadline = now + 3000;
    }

    void clear() {
        phase = Phase::Idle;
    }

    bool waiting() const {
        return phase == Phase::Waiting;
    }

    bool confirmed() const {
        return phase == Phase::Confirmed;
    }

    void observe(std::uint64_t now, int status, bool sameTrack) {
        if (phase == Phase::Idle)
            return;
        if (!sameTrack || status == 0 || status == 3) {
            clear();
            return;
        }
        if (status == 5) {
            phase = Phase::Confirmed;
            return;
        }
        if (confirmed() || now >= deadline)
            clear();
    }
};
}
