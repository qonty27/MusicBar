#pragma once
#include <cstdint>

namespace ynison::recovery {
using Tick = std::uint64_t;

// The helper outlives individual suspend/resume cycles.
struct DesktopCycle {
    Tick claimedUntil = 0, prepareUntil = 0;

    void reset(Tick now) {
        claimedUntil = 0;
        prepareUntil = now + 300000;
    }

    bool preparePlay(Tick now) const {
        return now < prepareUntil;
    }

    void playSent() {
        prepareUntil = 0;
    }

    void claim(Tick now) {
        claimedUntil = now + 300000;
    }

    bool allowed(Tick now, bool manual) const {
        return manual || now >= claimedUntil;
    }
};

struct Wake {
    Tick until = 0, nextScan = 0;
    bool waitingForPlayback = false;

    void linked(Tick now, bool playing) {
        waitingForPlayback = !playing;
        begin(now);
    }

    void playback(Tick now) {
        if (waitingForPlayback) {
            waitingForPlayback = false;
            begin(now);
        }
    }

    void begin(Tick now) {
        until = now + 300000;
        nextScan = now + 3000;
    }

    bool active(Tick now) const {
        return now < until;
    }

    bool scan(Tick now) {
        if (!active(now) || now < nextScan)
            return false;
        nextScan = now + 5000;
        return true;
    }
};
enum class Result { Verified, Retry, Stop };

// Called on the controller thread. Only read-only checks are eligible for retry.
struct Plan {
    Tick due = 0, expires = 0;
    unsigned generation = 0, attempts = 0;
    bool confirming = false;

    void cancel() {
        ++generation;
        due = expires = 0;
        attempts = 0;
        confirming = false;
    }

    void start(Tick now) {
        cancel();
        due = now + 3000;
        expires = now + 300000;
    }

    bool ready(Tick now) const {
        return due && now >= due && now < expires;
    }

    bool expired(Tick now) const {
        return expires && now >= expires;
    }

    bool finish(Tick now, unsigned ticket, Result result) {
        if (ticket != generation || !expires)
            return false;
        if (expired(now) || result == Result::Stop) {
            cancel();
            return false;
        }
        if (result == Result::Verified) {
            if (confirming) {
                cancel();
                return true;
            }
            confirming = true;
            due = now + 25000;
        } else {
            confirming = false;
            if (attempts >= 4) {
                cancel();
                return false;
            }
            due = now + (5000u << attempts++);
        }
        if (due >= expires)
            cancel();
        return false;
    }
};
}
