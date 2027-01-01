#pragma once
// Per-app volume and mute for the active MusicBar source.
// Closes on a click outside or Esc.
#include <windows.h>

#include <string>

namespace volume_popup {

// Just the app with this app_volume key, next to `anchor` (screen rectangle); closes it when open for that app.
void ToggleApp(HINSTANCE inst, const std::wstring& key, const RECT& anchor);
void Close();
bool IsOpen();

} // namespace volume_popup
