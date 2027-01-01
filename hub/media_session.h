#pragma once
// Desktop player sessions from Windows GSMTC. Browser sessions are excluded.
// A worker thread posts `msg` to `notify` whenever the snapshot changes.
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include "cover_art.h"

namespace media_session {

struct Snapshot {
    bool active = false; // a media session with something to show
    std::wstring title;
    std::wstring artist; // artist, or the channel / show (may be empty)
    std::wstring album;
    std::wstring app;   // the source app's display name ("Google Chrome", "Spotify")
    std::wstring appId; // its AppUserModelID ("Chrome", "Spotify.exe", "SpotifyAB.SpotifyMusic_...!Spotify")
    bool playing = false;
    bool canPrevious = false, canPlayPause = false, canNext = false;
    // Cover art, square, premultiplied BGRA, top-down; empty when the source has none.
    CoverArt art;
    int artSize = 0;
    unsigned artVersion = 0; // changes whenever the art changes
};

struct Timeline {
    long long duration = 0, position = 0;
    bool seekable = false;
};

Timeline Progress();
void Seek(double fraction, const Snapshot& expected);
enum class Command { Previous, PlayPause, Next, StartPlayback, BrowserPause, BrowserResume, ForgetPause };

// Starts the worker (once). Safe to call again after Stop().
void Start(HWND notify, UINT msg);
void Stop();
Snapshot Get();

struct Source {
    std::wstring id, name;
};

std::vector<Source> Sources();
// Request discovery only when Windows has not published an active session.
void RefreshSessions();
void SelectSource(const std::wstring& id);
// Sent to the current session on the worker thread; the snapshot follows through the change events.
void Send(Command c);

} // namespace media_session
