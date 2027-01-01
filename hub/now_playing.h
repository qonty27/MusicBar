#pragma once
// MusicBar taskbar and desktop player.
#include <windows.h>

namespace now_playing {

void Enable(HINSTANCE inst);
void Disable();
void RefreshMotion();
bool VolumeStep(bool louder);
constexpr UINT kMenuIds = 64;
void FillPosition(HMENU menu);
// Handles a command from that submenu (true), or returns false for any other command.
bool Command(UINT cmd);

} // namespace now_playing
