#pragma once

#include <windows.h>

namespace ads {

// Track a newly built menu. False requests the caller's unstyled native path.
bool trackFlyMenu(HWND owner, POINT point, HMENU menu, UINT& id);

} // namespace ads
