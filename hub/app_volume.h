#pragma once
// Per-app Core Audio sessions. The worker serves subscribers and browser auto-pause.
#include <windows.h>

#include <string>
#include <vector>

#include "app_volume_model.h"

namespace app_volume {

struct Snapshot {
    bool ready = false;    // the first enumeration is done
    std::vector<App> apps; // one per app, sorted by name, system sounds last
    unsigned version = 0;  // changes whenever anything above changes
};

void Subscribe(HWND hwnd, UINT msg);
void Unsubscribe(HWND hwnd);
Snapshot Get();

// Queued for the worker; the snapshot follows through Windows' notifications. `key` is App::key.
void SetVolume(const std::wstring& key, float scalar);
void SetMute(const std::wstring& key, bool muted);
void BrowserPause(bool enabled);
void Shutdown(); // at exit: stops the worker whoever still uses it

} // namespace app_volume

namespace app_volume {
float MenuPeak(const std::wstring& key);
}
