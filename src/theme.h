#pragma once

#include <windows.h>

namespace ads {

// Windows may use different themes for apps and the taskbar.
inline bool usesDarkTheme(PCWSTR setting = L"AppsUseLightTheme") {
    DWORD light = 1, size = sizeof(light);
    return RegGetValueW(HKEY_CURRENT_USER,
        L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        setting, RRF_RT_REG_DWORD, nullptr, &light, &size) == ERROR_SUCCESS && !light;
}

struct Colors {
    COLORREF surface, text, muted, border, hover, accent, onAccent, ring;
    bool dark;
};

// The tray menu can use this directly, including in the Lite build.
// Only the full panel replaces the neutral foreground with a system accent.
inline constexpr Colors neutralPalette(bool dark) {
    const auto gray = [](BYTE value) { return RGB(value, value, value); };
    const auto text = gray(dark ? 245 : 28);
    return {gray(dark ? 41 : 248), text, gray(dark ? 196 : 87),
            gray(dark ? 60 : 225), gray(dark ? 56 : 236), text,
            gray(dark ? 0 : 255), gray(dark ? 199 : 126), dark};
}

Colors makePalette(bool dark, COLORREF accent);
Colors palette();

} // namespace ads
