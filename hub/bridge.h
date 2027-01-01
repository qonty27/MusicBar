#pragma once
#include <string>
#include <vector>
#include "../services/service.h"

namespace musicbar {
extern std::wstring appId, audioKey;
void menuRequest(bool dislike = false);
void playIdle();
bool canResumeLinked(const std::wstring& source);
services::Capabilities features(const std::wstring& id);
void syncKeys();
void settings();
void exitApp();
unsigned buttonMask();
void snooze();
void wave(int mode);
int lastWave();
int pendingAction();
void flash(int action);
void addTrack();
void pickPlaybackPlaylist();
bool requestUpcoming();
void clearUpcoming();
const std::vector<std::wstring>& upcomingTitles();
const std::wstring& upcomingStatus();
void rateTrack(bool);
void trackChanged();
int rating();
bool marked(const std::wstring&, const std::wstring&, const std::wstring&);
void refresh();
void notify(const std::wstring&);
}
