#pragma once
#include <windows.h>
#include <string>
#include "strip_place.h"

namespace widget {
struct MonitorOption {
    std::wstring id, label;
};

std::wstring MonitorIdOf(HMONITOR);
std::wstring TaskbarMonitorId(HWND);
int FindMonitor(const std::vector<std::wstring>&, const std::wstring&);
std::vector<HWND> OtherTaskbars();
std::vector<MonitorOption> OtherMonitors();
void StopLookup();
void MeasureTaskbars(const std::vector<HWND>&);
bool CoveredByOthers(HWND);
bool ReadTaskbar(HWND, strip_place::Taskbar&);
}
