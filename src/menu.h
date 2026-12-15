#pragma once

#include "model.h"
#include <windows.h>

namespace ads {

bool useNativeMenu();

class TrayMenu {
public:
    static constexpr UINT firstDevice = 16; // Lower IDs are Action values.
    explicit TrayMenu(Status status);
    ~TrayMenu();
    TrayMenu(const TrayMenu&) = delete;
    TrayMenu& operator=(const TrayMenu&) = delete;
    bool add(unsigned group, PCWSTR escapedName, UINT id, bool checked);
    UINT track(HWND owner, POINT point);

private:
    HMENU menu_ = nullptr;
    HMENU groups_[4]{};
    PCWSTR empty_ = nullptr;
};

Command showMenu(HWND owner, POINT point, const Snapshot& data, Status status);

} // namespace ads
