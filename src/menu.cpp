#include "menu.h"
#include "i18n.h"
#include "startup.h"
#include "flymenu.h"

namespace ads {

bool useNativeMenu() {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof(contrast);
    BOOL reader = FALSE;
    SystemParametersInfoW(SPI_GETSCREENREADER, 0, &reader, 0);
    SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0);
    return reader || (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

TrayMenu::TrayMenu(Status status) {
    const auto& s = strings();
    empty_ = status == Status::Loading ? s.loading : status == Status::Offline ? s.offline : s.empty;
    menu_ = CreatePopupMenu();
    if (!menu_) return;
    for (unsigned i = 0; i < 4; ++i) {
        HMENU sub = CreatePopupMenu();
        if (!sub || !AppendMenuW(menu_, MF_POPUP, reinterpret_cast<UINT_PTR>(sub), s.groups[i])) {
            if (sub) DestroyMenu(sub);
            DestroyMenu(menu_);
            menu_ = nullptr;
            return;
        }
        groups_[i] = sub;
    }
    AppendMenuW(menu_, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu_, MF_STRING, static_cast<UINT>(Action::Refresh), s.refresh);
    AppendMenuW(menu_, MF_STRING, static_cast<UINT>(Action::Sound), s.settings);
    AppendMenuW(menu_, startupEnabled() ? MF_CHECKED : MF_STRING, static_cast<UINT>(Action::Startup), s.startup);
    AppendMenuW(menu_, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu_, MF_STRING, static_cast<UINT>(Action::Exit), s.exit);
}

TrayMenu::~TrayMenu() {
    if (menu_) DestroyMenu(menu_);
}

bool TrayMenu::add(unsigned group, PCWSTR escapedName, UINT id, bool checked) {
    return menu_ && group < 4 &&
           AppendMenuW(groups_[group], checked ? MF_CHECKED : MF_STRING, id, escapedName);
}

UINT TrayMenu::track(HWND owner, POINT point) {
    if (!menu_) return 0;
    for (auto sub : groups_)
        if (!GetMenuItemCount(sub)) AppendMenuW(sub, MF_GRAYED, 0, empty_);
    UINT id = 0;
    if (useNativeMenu() || !trackFlyMenu(owner, point, menu_, id)) {
        // The native fallback uses the system check marks and no decorative icons.
        SetForegroundWindow(owner);
        id = TrackPopupMenu(menu_, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON |
                            TPM_RIGHTALIGN | TPM_BOTTOMALIGN, point.x, point.y, 0, owner, nullptr);
    }
    PostMessageW(owner, WM_NULL, 0, 0);
    return id;
}

#ifndef ADS_LITE
Command showMenu(HWND owner, POINT point, const Snapshot& data, Status status) {
    TrayMenu menu(status);
    // A nested menu loop can receive new snapshots. Copy the IDs shown.
    std::vector<Selection> choices;
    if (status == Status::Ready) {
        unsigned group = 0;
        for (Flow flow : {Flow::Playback, Flow::Recording}) {
            const auto& endpoints = data.get(flow);
            for (Role role : {Role::Default, Role::Communications}) {
                for (const auto& device : endpoints.devices) {
                    const UINT id = TrayMenu::firstDevice + static_cast<UINT>(choices.size());
                    if (menu.add(group, menuLabel(device.name).c_str(), id, endpoints.matches(device.id, role)))
                        choices.push_back({flow, role, device.id});
                }
                ++group;
            }
        }
    }
    const UINT id = menu.track(owner, point);
    if (id <= static_cast<UINT>(Action::Exit)) return {static_cast<Action>(id)};
    const UINT index = id - TrayMenu::firstDevice;
    if (index >= choices.size()) return {};
    return {Action::Select, std::move(choices[index])};
}
#endif

} // namespace ads
