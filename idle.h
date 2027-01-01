#pragma once
#include <string_view>

namespace idle {
enum class Action { Finished, Session, Wait, Invoke, Open };

inline bool needsPlayerPlay(bool playing, bool usable, bool sent, bool expired) {
    return !playing && (!usable || (sent && expired));
}

inline Action choose(bool playing, bool session, bool windowReady, bool invoked, bool expired) {
    if (playing)
        return Action::Finished;
    if (!invoked && session)
        return Action::Session;
    if (expired)
        return Action::Open;
    if (windowReady && !invoked)
        return Action::Invoke;
    return Action::Wait;
}

inline Action selectedPlayer(std::wstring_view target, std::wstring_view source, bool playing, bool ready,
                             bool expired) {
    if (target.empty() || expired)
        return Action::Finished;
    if (source != target)
        return Action::Wait;
    if (playing)
        return Action::Finished;
    return ready ? Action::Session : Action::Wait;
}
}
