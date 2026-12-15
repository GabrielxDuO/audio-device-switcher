#include "tray.h"
#include "startup.h"
#include "theme.h"

#include <algorithm>

namespace ads {

Tray::Tray(HWND window) {
    data_.cbSize = sizeof(data_);
    data_.hWnd = window;
    data_.uID = 1;
    data_.uCallbackMessage = trayEvent;
    setTip(L"AudioDeviceSwitcher");
}

Tray::~Tray() {
    if (added_) Shell_NotifyIconW(NIM_DELETE, &data_);
}

void Tray::restore() {
    if (registerIcon()) KillTimer(data_.hWnd, Restore);
    else SetTimer(data_.hWnd, Restore, 3000, nullptr);
}

bool Tray::registerIcon() {
    // Explorer recreates its notification area on restart. A duplicate
    // TaskbarCreated broadcast may arrive while the icon still exists.
    added_ = false;
    updateTheme();
    if (!data_.hIcon) return false;
    data_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    if (!Shell_NotifyIconW(NIM_ADD, &data_) && !Shell_NotifyIconW(NIM_MODIFY, &data_))
        return false;

    data_.uVersion = NOTIFYICON_VERSION_4;
    if (!Shell_NotifyIconW(NIM_SETVERSION, &data_)) {
        Shell_NotifyIconW(NIM_DELETE, &data_);
        return false;
    }
    added_ = true;
    return true;
}

void Tray::updateTheme() {
    const bool dark = usesDarkTheme(L"SystemUsesLightTheme");
    data_.hIcon = icon_.get(GetSystemMetrics(SM_CXSMICON),
                            dark ? RGB(248, 250, 255) : RGB(21, 24, 28));
    if (!data_.hIcon) return;
    if (added_) {
        data_.uFlags = NIF_ICON | NIF_SHOWTIP;
        Shell_NotifyIconW(NIM_MODIFY, &data_);
    }
}

void Tray::setTip(std::wstring_view text) {
    // Shell limits are in UTF-16 units. Keep surrogate pairs intact.
    size_t count = std::min(text.size(), ARRAYSIZE(data_.szTip) - 1);
    if (count && IS_HIGH_SURROGATE(text[count - 1])) --count;
    if (count) memcpy(data_.szTip, text.data(), count * sizeof(wchar_t));
    data_.szTip[count] = L'\0';
    if (added_) {
        data_.uFlags = NIF_TIP | NIF_SHOWTIP;
        Shell_NotifyIconW(NIM_MODIFY, &data_);
    }
}

RECT Tray::bounds() const {
    NOTIFYICONIDENTIFIER id{};
    id.cbSize = sizeof(id);
    id.hWnd = data_.hWnd;
    id.uID = data_.uID;
    RECT rect{};
    if (SUCCEEDED(Shell_NotifyIconGetRect(&id, &rect)) && !IsRectEmpty(&rect))
        return rect;
    POINT point{};
    GetCursorPos(&point);
    return {point.x, point.y, point.x + 1, point.y + 1};
}

} // namespace ads
