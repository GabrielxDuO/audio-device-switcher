#pragma once
#include <windows.h>

namespace ads {

// Both executables can activate an already running copy of either edition.
inline constexpr UINT trayEvent = WM_APP + 1, changed = WM_APP + 2;
inline constexpr UINT ready = WM_APP + 3, openApp = WM_APP + 4;
enum Timer : UINT_PTR { Debounce = 1, Restore, Retry, TestTimeout };

template<class App>
LRESULT CALLBACK windowProc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return app ? app->message(msg, wp, lp) : DefWindowProcW(window, msg, wp, lp);
}

int runWindow(HINSTANCE instance, bool testing, WNDPROC proc, int (*run)(HWND, bool));
int messageLoop();
bool hasAppResources(HINSTANCE instance);

bool startupEnabled();
bool setStartup(bool enabled);
bool soundSettings(HWND owner);

} // namespace ads
