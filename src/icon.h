#pragma once

#include <windows.h>

namespace ads {

// A size- and theme-specific tray icon sampled from the embedded artwork.
class AppIcon {
public:
    AppIcon() = default;
    ~AppIcon() { if (icon_) DestroyIcon(icon_); }
    AppIcon(const AppIcon&) = delete;
    AppIcon& operator=(const AppIcon&) = delete;
    HICON get(int size, COLORREF color);

private:
    HICON icon_ = nullptr;
    int size_ = 0;
    COLORREF color_ = 0;
};

} // namespace ads
