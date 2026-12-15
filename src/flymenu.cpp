#include "flymenu.h"
#include "menu_surface.h"

#include <algorithm>
#include <shellscalingapi.h>
#include <windowsx.h>

namespace ads {
namespace {

constexpr wchar_t popupClass[] = L"ADS.TrayMenu";
constexpr UINT_PTR hoverTimer = 1;

struct Popup {
    MenuSurface surface;
    HWND window = nullptr;
    bool dismissed = false, tracking = false;

    ~Popup() { if (window) DestroyWindow(window); }

    static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        }
        auto* popup = reinterpret_cast<Popup*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!popup) return DefWindowProcW(hwnd, msg, wp, lp);
        switch (msg) {
        case WM_PRINTCLIENT: case WM_PRINT:
            popup->surface.print(reinterpret_cast<HDC>(wp));
            return 0;
        case WM_NCHITTEST: {
            const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            return PtInRect(&popup->surface.bounds, pt) ? HTCLIENT : HTTRANSPARENT;
        }
        case WM_MOUSEACTIVATE:
            if (popup->surface.child) return MA_NOACTIVATE;
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) != WA_INACTIVE || popup->surface.child) break;
            [[fallthrough]];
        case WM_CANCELMODE: case WM_DISPLAYCHANGE: case WM_CLOSE:
            popup->dismissed = true;
            PostMessageW(hwnd, WM_NULL, 0, 0);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    bool create(HWND owner) {
        WNDCLASSW wc{};
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = popupClass;
        wc.lpfnWndProc = proc;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        const DWORD style = WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW |
                            (surface.child ? WS_EX_NOACTIVATE : 0);
        window = CreateWindowExW(style, popupClass, L"", WS_POPUP, 0, 0, 0, 0,
                                 owner, nullptr, wc.hInstance, this);
        return window != nullptr;
    }
};

class MenuSession {
    MenuRenderer renderer_;
    Popup root_, sub_;
    RECT work_{};
    UINT dpi_ = 96;
    bool expanded_ = false, done_ = false;
    int pending_ = -1;
    POINT lastParent_{};
    bool haveParentPoint_ = false;
    UINT result_ = 0;

    int px(int dip) const { return MulDiv(dip, dpi_, 96); }
    int dip(int pixels) const { return MulDiv(pixels, 96, dpi_); }

    bool show(Popup& popup, HWND owner, HMENU menu, POINT anchor, bool nested) {
        auto& s = popup.surface;
        if (!s.prepare(menu, nested, dip(work_.bottom - work_.top))) return false;
        s.width = renderer_.measure(s);
        const int w = px(s.width), h = px(s.height);
        if (w > work_.right - work_.left || h > work_.bottom - work_.top) return false;
        int x = anchor.x - w, y = anchor.y - h;
        if (nested) {
            const auto& parent = root_.surface;
            x = parent.bounds.right - px(2);
            if (x + w > work_.right) x = parent.bounds.left - w + px(2);
            y = parent.bounds.top + px(parent.rowTop(parent.selected) - s.pad);
        }
        x = std::clamp<int>(x, work_.left, work_.right - w);
        y = std::clamp<int>(y, work_.top, work_.bottom - h);
        s.bounds = {x, y, x+w, y+h};
        if (!popup.window && !popup.create(owner)) return false;
        popup.dismissed = false;
        if (!renderer_.draw(popup.window, s)) return false;
        if (!IsWindowVisible(popup.window))
            ShowWindow(popup.window, nested ? SW_SHOWNOACTIVATE : SW_SHOW);
        return true;
    }

    void cancelHover() {
        if (pending_ >= 0) KillTimer(root_.window, hoverTimer);
        pending_ = -1;
    }

    void collapse() {
        cancelHover();
        if (expanded_) ShowWindow(sub_.window, SW_HIDE);
        haveParentPoint_ = sub_.tracking = false;
        expanded_ = false;
    }

    void select(Popup& popup, int index) {
        auto& s = popup.surface;
        if (s.selected == index) return;
        // When moving between categories, update the existing child in place.
        // Hiding it first makes the flyout flash as the pointer moves.
        if (!s.child && (index < 0 || !GetSubMenu(s.menu, index))) collapse();
        s.selected = index;
        if (index >= 0) s.first = std::clamp(s.first, index - s.visible + 1, index);
        if (!renderer_.draw(popup.window, s)) done_ = true;
    }

    void expand(bool keyboard) {
        cancelHover();
        const auto& parent = root_.surface;
        if (parent.selected < 0) return;
        HMENU items = GetSubMenu(parent.menu, parent.selected);
        if (!items) return;
        if (!expanded_ || sub_.surface.menu != items) {
            if (!show(sub_, root_.window, items, {}, true)) {
                collapse();
                return;
            }
            expanded_ = true;
        }
        if (keyboard && sub_.surface.enabled(0)) select(sub_, 0);
    }

    void activate(Popup& popup) {
        auto& s = popup.surface;
        if (!s.enabled(s.selected)) return;
        if (GetSubMenu(s.menu, s.selected)) {
            expand(true);
            return;
        }
        const UINT id = GetMenuItemID(s.menu, s.selected);
        if (id && id != UINT_MAX) {
            result_ = id;
            done_ = true;
        }
    }

    void key(WPARAM vk) {
        cancelHover();
        haveParentPoint_ = false;
        Popup& popup = expanded_ ? sub_ : root_;
        auto& s = popup.surface;
        switch (vk) {
        case VK_ESCAPE:
            if (expanded_) collapse();
            else done_ = true;
            return;
        case VK_LEFT: collapse(); return;
        case VK_RIGHT: expand(true); return;
        case VK_RETURN: case VK_SPACE: activate(popup); return;
        case VK_UP: case VK_DOWN: case VK_HOME: case VK_END: case VK_TAB: {
            const int direction = (vk == VK_UP || vk == VK_END ||
                                   (vk == VK_TAB && GetKeyState(VK_SHIFT) < 0)) ? -1 : 1;
            int i = s.selected;
            if (i < 0 || vk == VK_HOME || vk == VK_END) i = direction > 0 ? -1 : s.count;
            for (int n = 0; n < s.count; ++n) {
                i = (i + s.count + direction) % s.count;
                if (s.enabled(i)) { select(popup, i); return; }
            }
        }
        }
    }

    void pointTo(int index) {
        cancelHover();
        select(root_, index);
        if (index >= 0 && !done_) expand(false);
    }

    void mouse(Popup& popup, const MSG& msg) {
        auto& s = popup.surface;
        if (msg.message == WM_MOUSEWHEEL) {
            if (!expanded_) return;
            auto& list = sub_.surface;
            const int step = GET_WHEEL_DELTA_WPARAM(msg.wParam) > 0 ? -3 : 3;
            int next = std::clamp(list.first + step, 0, list.count - list.visible);
            if (next != list.first) {
                list.first = next;
                list.selected = -1;
                if (!renderer_.draw(sub_.window, list)) done_ = true;
            }
            return;
        }
        const int margin = px(s.shadow);
        const POINT pt{s.bounds.left + GET_X_LPARAM(msg.lParam) - margin,
                       s.bounds.top + GET_Y_LPARAM(msg.lParam) - margin};
        const int index = PtInRect(&s.bounds, pt)
            ? s.hit((pt.y - s.bounds.top) * 96 / static_cast<int>(dpi_)) : -1;
        if (msg.message != WM_MOUSEMOVE) {
            // A click always wins over diagonal travel protection.
            cancelHover();
            haveParentPoint_ = false;
            if (index < 0) return;
            select(popup, index);
            if (GetSubMenu(s.menu, index)) expand(false);
            else if (msg.message == WM_LBUTTONUP || msg.message == WM_RBUTTONUP) activate(popup);
            return;
        }

        // Arm once per entry. Checking the window under the cursor on every
        // move can involve a synchronous hit test on another UI thread.
        if (!popup.tracking) {
            POINT cursor{};
            if (GetCursorPos(&cursor) && PtInRect(&s.bounds, cursor) &&
                WindowFromPoint(cursor) == popup.window) {
                TRACKMOUSEEVENT leave{sizeof(leave), TME_LEAVE, popup.window, 0};
                popup.tracking = TrackMouseEvent(&leave) != FALSE;
            }
        }
        if (s.child) {
            haveParentPoint_ = false;
            cancelHover();
            select(popup, index);
            return;
        }
        if (expanded_ && index >= 0 && index != s.selected && haveParentPoint_ &&
            s.movingToChild(lastParent_, pt, sub_.surface.bounds)) {
            // Keep the current path open briefly while crossing a neighbouring
            // row. Never wait for a timer on vertical movement or first hover.
            if (pending_ < 0 && !SetTimer(root_.window, hoverTimer, 85, nullptr)) {
                pointTo(index);
                return;
            }
            pending_ = index;
            return;
        }
        if (index != s.selected && (index >= 0 || !expanded_)) {
            pointTo(index);
        } else {
            cancelHover();
            if (expanded_ && index == s.selected) select(sub_, -1);
        }
        lastParent_ = pt;
        haveParentPoint_ = index >= 0;
    }

public:
    bool track(HWND owner, POINT anchor, HMENU menu, UINT& id) {
        const auto monitor = MonitorFromPoint(anchor, MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        if (!GetMonitorInfoW(monitor, &info)) return false;
        UINT y = 96;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_, &y);
        work_ = info.rcWork;
        InflateRect(&work_, -px(8), -px(8));
        if (!renderer_.init(dpi_, usesDarkTheme()) || !show(root_, owner, menu, anchor, false)) return false;
        SetForegroundWindow(root_.window);
        SetFocus(root_.window);
        // Like TrackPopupMenu, keep pumping device updates and owner messages
        // while using the fixed menu snapshot supplied by the caller.
        MSG msg{};
        while (!done_ && !root_.dismissed) {
            const int got = GetMessageW(&msg, nullptr, 0, 0);
            if (got <= 0) {
                if (got == 0) PostQuitMessage(static_cast<int>(msg.wParam));
                break;
            }
            if (root_.dismissed) {
                // Deactivation can be sent while GetMessage is waiting for
                // a posted device update. Do not lose the owner's message.
                if (msg.hwnd == owner) DispatchMessageW(&msg);
                break;
            }
            const bool child = expanded_ && msg.hwnd == sub_.window;
            if (msg.message == WM_KEYDOWN && (msg.hwnd == root_.window || child || msg.hwnd == owner)) {
                key(msg.wParam);
                continue;
            }
            if (msg.message == WM_SYSKEYDOWN) break;
            if (msg.hwnd == root_.window && msg.message == WM_TIMER && msg.wParam == hoverTimer) {
                if (pending_ >= 0) {
                    haveParentPoint_ = false;
                    pointTo(pending_);
                }
                continue;
            }
            if (msg.message == WM_MOUSELEAVE && (child || msg.hwnd == root_.window)) {
                auto& popup = child ? sub_ : root_;
                popup.tracking = false;
                if (!child) {
                    haveParentPoint_ = false;
                    cancelHover();
                }
                if (child || !expanded_) select(popup, -1);
                continue;
            }
            if ((msg.hwnd == root_.window || child) &&
                (msg.message == WM_MOUSEMOVE || msg.message == WM_MOUSEWHEEL ||
                 msg.message == WM_LBUTTONDOWN || msg.message == WM_LBUTTONUP ||
                 msg.message == WM_RBUTTONDOWN || msg.message == WM_RBUTTONUP)) {
                mouse(child ? sub_ : root_, msg);
                continue;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        id = result_;
        return true;
    }
};

} // namespace

bool trackFlyMenu(HWND owner, POINT point, HMENU menu, UINT& id) {
    MenuSession session;
    return session.track(owner, point, menu, id);
}

} // namespace ads
