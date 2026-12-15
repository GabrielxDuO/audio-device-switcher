#pragma once

#include "icon.h"
#include <windows.h>
#include <shellapi.h>
#include <string_view>

namespace ads {

// The owner window must outlive its tray icon.
class Tray {
public:
    explicit Tray(HWND window);
    ~Tray();
    Tray(const Tray&) = delete;
    Tray& operator=(const Tray&) = delete;

    void restore();
    void updateTheme();
    void setTip(std::wstring_view text);
    RECT bounds() const;

private:
    bool registerIcon();
    AppIcon icon_;
    NOTIFYICONDATAW data_{};
    bool added_ = false;
};

} // namespace ads
