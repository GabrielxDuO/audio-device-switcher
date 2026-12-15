#include "check.h"
#include "i18n.h"
#include "panel.h"

#include <commctrl.h>

int main() {
    using namespace ads;
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
    CHECK(InitCommonControlsEx(&controls));
    // Exercise the actual layout and input paths without showing a flyout,
    // taking focus, synthesizing system input or opening an audio endpoint.
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
        L"STATIC", L"", WS_POPUP | WS_DISABLED, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    CHECK(window);
    HRGN empty = CreateRectRgn(0, 0, 0, 0);
    CHECK(empty && SetWindowRgn(window, empty, FALSE));
    ShowWindow(window, SW_SHOWNOACTIVATE);
    Snapshot data;
    data.playback.devices = {{L"out", L"Speakers"}};
    const std::wstring longName = L"Microphone " + std::wstring(50, L'W');
    data.recording.devices = {{L"in", longName}};
    {
        Panel panel(window, data);
        panel.update(Status::Ready, nullptr);
        CHECK(panel.paint());
        RECT client{};
        CHECK(GetClientRect(window, &client));
        // Inputs and tooltip rectangles are client-relative, including the
        // shadow. All interaction coordinates below use the panel body in DIP.
        constexpr int width = 368, shadow = FlyoutSurface::shadow;
        auto px = [&](int value) { return MulDiv(value + shadow, client.right, width + 2 * shadow); };
        POINT origin{};
        CHECK(ClientToScreen(window, &origin));
        auto contains = [&](int x, int y) {
            return panel.contains({origin.x + px(x), origin.y + px(y)});
        };
        auto click = [&](int x, int y) {
            const auto point = MAKELPARAM(px(x), px(y));
            panel.input(WM_LBUTTONDOWN, MK_LBUTTON, point);
            return panel.input(WM_LBUTTONUP, 0, point);
        };
        auto key = [&](WPARAM vk) { return panel.input(WM_KEYDOWN, vk, 0); };
        auto selects = [](const Command& cmd, Flow flow, Role role) {
            return cmd.action == Action::Select && cmd.selection.flow == flow &&
                cmd.selection.role == role && cmd.selection.id == (flow == Flow::Playback ? L"out" : L"in");
        };
        constexpr int name = 35, primary = 294, comms = 338, speaker = 93, mic = 166;
        CHECK(contains(name, speaker) && contains(width - 2, mic));
        CHECK(!contains(-shadow / 2, speaker) && !contains(width + shadow / 2, speaker));
        CHECK(!contains(primary, -shadow / 2));
        CHECK(click(345, -shadow / 2).action == Action::None);
        CHECK(selects(click(name, speaker), Flow::Playback, Role::Both));
        CHECK(selects(click(name, mic), Flow::Recording, Role::Both));
        CHECK(selects(click(primary, speaker), Flow::Playback, Role::Default));
        CHECK(selects(click(comms, mic), Flow::Recording, Role::Communications));
        CHECK(click(309, 22).action == Action::Refresh);
        CHECK(click(345, 22).action == Action::Sound);
        CHECK(click(365, 22).action == Action::None);
        CHECK(click(365, speaker).action == Action::None);

        // Query registered tooltip regions directly, without a mouse or timers.
        HWND tips = nullptr;
        EnumThreadWindows(GetCurrentThreadId(), [](HWND hwnd, LPARAM arg) -> BOOL {
            wchar_t cls[64]{};
            GetClassNameW(hwnd, cls, 64);
            if (wcscmp(cls, TOOLTIPS_CLASSW)) return TRUE;
            *reinterpret_cast<HWND*>(arg) = hwnd;
            return FALSE;
        }, reinterpret_cast<LPARAM>(&tips));
        CHECK(tips);
        auto tip = [&](int x, int y) {
            TTHITTESTINFOW hit{};
            hit.hwnd = window;
            hit.pt = {px(x), px(y)};
            hit.ti.cbSize = sizeof(hit.ti);
            if (!SendMessageW(tips, TTM_HITTESTW, 0, reinterpret_cast<LPARAM>(&hit)))
                return std::wstring{};
            wchar_t text[256]{};
            hit.ti.lpszText = text;
            SendMessageW(tips, TTM_GETTEXTW, 256, reinterpret_cast<LPARAM>(&hit.ti));
            return std::wstring(text);
        };
        CHECK(tip(primary, speaker) == strings().hint);
        CHECK(tip(comms, mic) == strings().hint);
        CHECK(tip(name, speaker).empty());
        CHECK(tip(name, mic) == longName);
        CHECK(tip(345, 22) == strings().settings);

        // Sample beside the circular glyphs so antialiasing and font metrics
        // cannot affect the check. Hovering the name lights both controls.
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bitmap = CreateBitmap(client.right, client.bottom, 1, 32, nullptr);
        CHECK(dc && bitmap);
        const auto previous = SelectObject(dc, bitmap);
        CHECK(previous);
        panel.input(WM_MOUSEMOVE, 0, MAKELPARAM(px(name), px(speaker)));
        CHECK(panel.paint());
        panel.print(dc);
        const auto colors = palette();
        CHECK(GetPixel(dc, px(primary - 11), px(speaker)) == colors.hover);
        CHECK(GetPixel(dc, px(comms - 11), px(speaker)) == colors.hover);
        CHECK(GetPixel(dc, px(comms - 11), px(mic)) == colors.surface);
        SelectObject(dc, previous);
        DeleteObject(bitmap);
        DeleteDC(dc);

        key(VK_HOME);
        CHECK(selects(key(VK_RETURN), Flow::Playback, Role::Default));
        key(VK_RIGHT);
        key(VK_DOWN);
        CHECK(selects(key(VK_SPACE), Flow::Recording, Role::Communications));
        key(VK_TAB);
        CHECK(key(VK_RETURN).action == Action::Refresh);
        key(VK_TAB);
        CHECK(key(VK_RETURN).action == Action::Sound);
        key(VK_TAB);
        CHECK(selects(key(VK_RETURN), Flow::Playback, Role::Both));

        // Scrolling moves the device targets, but never the header.
        for (int i = 1; i <= 20; ++i)
            data.playback.devices.push_back({std::to_wstring(i), L"Headphones"});
        panel.update(Status::Ready, nullptr, true);
        panel.input(WM_MOUSEWHEEL, MAKEWPARAM(0, -WHEEL_DELTA), 0);
        CHECK(click(name, speaker).selection.id == L"2");
        CHECK(click(345, 22).action == Action::Sound);
        panel.input(WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), 0);
        CHECK(selects(click(name, speaker), Flow::Playback, Role::Both));
        key(VK_ESCAPE);
        CHECK(!IsWindowVisible(window));
    }
    DestroyWindow(window);
}
