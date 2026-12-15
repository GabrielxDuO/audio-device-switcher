#include "theme.h"

#include <cmath>
#include <dwmapi.h>

namespace ads {
namespace {

COLORREF systemAccent() {
    DWORD color = 0, size = sizeof(color);
    // Explorer stores the unshaded accent as AABBGGRR, already in GDI order.
    if (RegGetValueW(HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
            L"AccentColorMenu", RRF_RT_REG_DWORD, nullptr, &color, &size) == ERROR_SUCCESS)
        return color & 0x00ffffff;

    // DWM's glass color uses AARRGGBB instead.
    BOOL opaque = FALSE;
    if (SUCCEEDED(DwmGetColorizationColor(&color, &opaque)))
        return RGB(color >> 16, color >> 8, color);
    return GetSysColor(COLOR_HIGHLIGHT);
}

COLORREF blend(COLORREF from, COLORREF to, int percent) {
    auto channel = [percent](int a, int b) {
        return (a * (100 - percent) + b * percent + 50) / 100;
    };
    return RGB(channel(GetRValue(from), GetRValue(to)),
               channel(GetGValue(from), GetGValue(to)),
               channel(GetBValue(from), GetBValue(to)));
}

double luminance(COLORREF color) {
    auto linear = [](BYTE value) {
        const double s = value / 255.0;
        return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(GetRValue(color)) + 0.7152 * linear(GetGValue(color))
         + 0.0722 * linear(GetBValue(color));
}

} // namespace

Colors makePalette(bool dark, COLORREF accent) {
    const auto black = RGB(0, 0, 0), white = RGB(255, 255, 255);
    Colors c = neutralPalette(dark);

    // Hover is the lower-contrast background in both modes. Keep it neutral
    // and adjust only the accent until text is readable on either surface.
    const double hover = luminance(c.hover) + 0.05;
    for (int percent = 0; percent <= 100; percent += 5) {
        c.accent = blend(accent, dark ? white : black, percent);
        const double foreground = luminance(c.accent) + 0.05;
        const double contrast = dark ? foreground / hover : hover / foreground;
        if (contrast >= 4.5) break;
    }
    return c;
}

Colors palette() {
    return makePalette(usesDarkTheme(), systemAccent());
}

} // namespace ads
