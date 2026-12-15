#include "panel.h"
#include "i18n.h"
#include "menu_icons.h"

#include <algorithm>
#include <commctrl.h>
#include <shellscalingapi.h>
#include <windowsx.h>

namespace ads {

Panel::Panel(HWND window, const Snapshot& snapshot) : window_(window), snapshot_(snapshot) {}

Panel::~Panel() {
    clearTips();
}

bool Panel::show(RECT anchor, bool keyboard) {
    anchor_ = anchor;
    offset_ = wheel_ = 0;
    focus_ = -1;
    if (!layout()) return false;
    if (keyboard) focus(deviceButtons() ? Primary : 0);
    // Supply the first complete frame before activating the layered window.
    if (!paint()) return false;
    ShowWindow(window_, SW_SHOW);
    SetForegroundWindow(window_);
    SetFocus(window_);
    return true;
}

void Panel::hide() {
    if (GetCapture() == window_) ReleaseCapture();
    if (IsWindowVisible(window_)) ShowWindow(window_, SW_HIDE);
    clearTips();
    buttons_.clear();
    graphics_.reset();
    focus_ = pressed_ = hover_ = -1;
}

void Panel::update(Status status, const wchar_t* statusText, bool devicesChanged) {
    const bool rebuild = status != status_ || devicesChanged;
    status_ = status;
    statusText_ = statusText;
    if (!IsWindowVisible(window_)) return;
    // Changing a checkmark must not interrupt the next click, lose keyboard
    // focus, or move the flyout while the user is switching several roles.
    if (rebuild) {
        if (!layout() || !paint()) hide();
    } else InvalidateRect(window_, nullptr, FALSE);
}

RECT Panel::cell(Column column, int top, int bottom) const {
    constexpr int colWidth = 44, gap = 8;
    if (column == Name)
        return {px(16), top, width_ - px(rightInset + 2 * colWidth + gap), bottom};
    const int right = rightInset + (column == Primary ? colWidth : 0);
    return {width_ - px(right + colWidth), top, width_ - px(right), bottom};
}

bool Panel::layout() {
    const auto& s = strings();
    const HMONITOR monitor = MonitorFromRect(&anchor_, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(monitor, &info);
    RECT work = info.rcWork;
    UINT xDpi = 96, yDpi = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &xDpi, &yDpi))) xDpi = 96;
    if (!graphics_ || dpi_ != static_cast<int>(xDpi)) {
        dpi_ = static_cast<int>(xDpi);
        auto& g = graphics_.emplace();
        if (!g.init(dpi_) || !g.format(g.title, 16, DWRITE_FONT_WEIGHT_MEDIUM) ||
            !g.format(g.heading, 13, DWRITE_FONT_WEIGHT_MEDIUM) ||
            !g.format(g.small, 12, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER) ||
            !g.format(g.centered, 13, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER)) {
            graphics_.reset();
            return false;
        }
    }
    InflateRect(&work, -px(10), -px(10));
    width_ = std::min<int>(work.right - work.left, px(368));

    // A hot-plug during a click must not transfer that click to another device.
    if (GetCapture() == window_) ReleaseCapture();
    Command previous;
    if (focus_ >= 0) previous = buttons_[focus_].command;
    hover_ = pressed_ = focus_ = -1;
    clearTips();
    buttons_.clear();
    viewport_ = {0, px(44), width_, 0};
    int y = viewport_.top + px(6);
    size_t group = 0;
    if (status_ == Status::Ready) {
        for (Flow flow : {Flow::Playback, Flow::Recording}) {
            if (group) y += px(13);
            headings_[group++] = y;
            y += px(headingHeight);
            const auto& devices = snapshot_.get(flow).devices;
            if (devices.empty()) y += px(rowHeight);
            for (const auto& d : devices) {
                const int end = y + px(rowHeight);
                const RECT name = cell(Name, y, end);
                const bool clipped = graphics_->textWidth(d.name.c_str()) >
                                     graphics_->dip(name.right - name.left);
                buttons_.push_back({name, {Action::Select, {flow, Role::Both, d.id}},
                                    clipped ? d.name : L""});
                buttons_.push_back({cell(Primary, y, end),
                                    {Action::Select, {flow, Role::Default, d.id}}, s.hint});
                buttons_.push_back({cell(Comms, y, end),
                                    {Action::Select, {flow, Role::Communications, d.id}}, s.hint});
                y = end;
            }
        }
    } else {
        y += px(82);
    }
    y += px(9);
    height_ = std::min<int>({work.bottom - work.top, px(520), y});
    viewport_.bottom = height_;
    maxScroll_ = std::max<int>(0, y - viewport_.bottom);
    offset_ = std::min(offset_, maxScroll_);

    buttons_.push_back({{width_ - px(76), px(5), width_ - px(42), px(39)},
                        {Action::Refresh}, s.refresh});
    buttons_.push_back({{width_ - px(40), px(5), width_ - px(6), px(39)},
                        {Action::Sound}, s.settings});

    for (int i = 0; i < static_cast<int>(buttons_.size()); ++i) {
        const auto& cmd = buttons_[i].command;
        if (previous.action == cmd.action && previous.selection.id == cmd.selection.id &&
            previous.selection.role == cmd.selection.role) {
            const RECT& row = buttons_[i].rect;
            if (i >= deviceButtons() || (row.top - offset_ >= viewport_.top &&
                row.bottom - offset_ <= viewport_.bottom)) focus_ = i;
            break;
        }
    }

    int x = std::clamp<LONG>((anchor_.left + anchor_.right - width_) / 2,
                             work.left, work.right - width_);
    int top = anchor_.top - px(8) - height_;
    if (top < work.top) top = anchor_.bottom + px(8);
    top = std::clamp<LONG>(top, work.top, work.bottom - height_);
    graphics_->surface.bounds = {x, top, x + width_, top + height_};
    tooltips();
    return true;
}

void Panel::clearTips() {
    if (tips_) DestroyWindow(tips_);
    tips_ = nullptr;
}

void Panel::tooltips() {
    clearTips();
    tips_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, TOOLTIPS_CLASSW, nullptr,
        WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP, 0, 0, 0, 0, window_, nullptr,
        GetModuleHandleW(nullptr), nullptr);
    if (!tips_) return;
    SendMessageW(tips_, TTM_SETMAXTIPWIDTH, 0, px(400));
    for (int i = 0; i < static_cast<int>(buttons_.size()); ++i) {
        auto& button = buttons_[i];
        if (button.tip.empty()) continue;
        TOOLINFOW tool{};
        tool.cbSize = sizeof(tool);
        tool.hwnd = window_;
        tool.uId = i + 1;
        tool.uFlags = TTF_SUBCLASS;
        tool.rect = button.rect;
        if (i < deviceButtons()) {
            OffsetRect(&tool.rect, 0, -offset_);
            if (!IntersectRect(&tool.rect, &tool.rect, &viewport_)) continue;
        }
        OffsetRect(&tool.rect, px(FlyoutSurface::shadow), px(FlyoutSurface::shadow));
        tool.lpszText = button.tip.data();
        SendMessageW(tips_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    }
}

bool Panel::contains(POINT screen) const {
    return graphics_ && PtInRect(&graphics_->surface.bounds, screen);
}

int Panel::hit(POINT point) const {
    point.x -= px(FlyoutSurface::shadow);
    point.y -= px(FlyoutSurface::shadow);
    for (int i = 0; i < static_cast<int>(buttons_.size()); ++i) {
        auto pt = point;
        if (i < deviceButtons()) {
            if (!PtInRect(&viewport_, pt)) continue;
            pt.y += offset_;
        }
        if (PtInRect(&buttons_[i].rect, pt)) return i;
    }
    return -1;
}

void Panel::scroll(int offset) {
    int next = std::clamp(offset, 0, maxScroll_);
    if (next == offset_) return;
    offset_ = next;
    pressed_ = hover_ = -1;
    tooltips();
    InvalidateRect(window_, nullptr, FALSE);
}

void Panel::focus(int target) {
    const int count = static_cast<int>(buttons_.size());
    focus_ = (target + count) % count;
    if (focus_ < deviceButtons()) {
        const RECT& rect = buttons_[focus_].rect;
        if (rect.top - offset_ < viewport_.top)
            scroll(rect.top - viewport_.top - px(headingHeight));
        if (rect.bottom - offset_ > viewport_.bottom)
            scroll(rect.bottom - viewport_.bottom);
    }
    hover_ = -1;
    InvalidateRect(window_, nullptr, FALSE);
}

Command Panel::input(UINT message, WPARAM key, LPARAM param) {
    const int count = static_cast<int>(buttons_.size());
    if (!count || !IsWindowVisible(window_)) return {};
    const POINT pt{GET_X_LPARAM(param), GET_Y_LPARAM(param)};
    switch (message) {
    case WM_MOUSEMOVE: {
        const int item = hit(pt);
        if (item != hover_) {
            hover_ = item;
            focus_ = -1;
            TRACKMOUSEEVENT event{sizeof(event), TME_LEAVE, window_, 0};
            TrackMouseEvent(&event);
            InvalidateRect(window_, nullptr, FALSE);
        }
        break;
    }
    case WM_MOUSELEAVE:
        hover_ = -1;
        InvalidateRect(window_, nullptr, FALSE);
        break;
    case WM_MOUSEWHEEL:
        wheel_ += GET_WHEEL_DELTA_WPARAM(key);
        if (focus_ >= 0) {
            focus_ = -1;
            InvalidateRect(window_, nullptr, FALSE);
        }
        scroll(offset_ - (wheel_ / WHEEL_DELTA) * 2 * px(rowHeight));
        wheel_ %= WHEEL_DELTA;
        break;
    case WM_LBUTTONDOWN:
        pressed_ = hit(pt);
        if (pressed_ >= 0) SetCapture(window_);
        break;
    case WM_CAPTURECHANGED:
        pressed_ = -1;
        break;
    case WM_LBUTTONUP: {
        int clicked = pressed_;
        if (GetCapture() == window_) ReleaseCapture();
        if (clicked >= 0 && clicked == hit(pt)) return buttons_[clicked].command;
        break;
    }
    case WM_KEYDOWN:
        switch (key) {
        case VK_ESCAPE: hide(); break;
        case VK_F5: return {Action::Refresh};
        case VK_TAB:
            focus(focus_ < 0 ? 0 : focus_ + (GetKeyState(VK_SHIFT) < 0 ? -1 : 1));
            break;
        case VK_HOME: focus(deviceButtons() ? Primary : 0); break;
        case VK_END: focus(deviceButtons() ? deviceButtons() - Columns + Primary : 0); break;
        case VK_UP: case VK_DOWN:
            if (focus_ < 0 || focus_ >= deviceButtons()) focus(deviceButtons() ? Primary : 0);
            else focus((focus_ + (key == VK_UP ? -Columns : Columns) + deviceButtons()) % deviceButtons());
            break;
        case VK_LEFT: case VK_RIGHT:
            if (focus_ >= 0 && focus_ < deviceButtons())
                focus(focus_ / Columns * Columns + (key == VK_RIGHT ? Comms : Primary));
            break;
        case VK_SPACE: case VK_RETURN:
            if (focus_ >= 0 && !(param & (1L << 30))) return buttons_[focus_].command;
            break;
        }
        break;
    }
    return {};
}

void Panel::print(HDC dest) const {
    if (graphics_) graphics_->surface.print(dest);
}

bool Panel::paint() {
    if (!graphics_ || buttons_.empty() || width_ <= 0 || height_ <= 0) return false;
    const int count = deviceButtons();
    if (status_ == Status::Ready && static_cast<size_t>(count) !=
        Columns * (snapshot_.playback.devices.size() + snapshot_.recording.devices.size())) return false;

    const auto& s = strings();
    const auto c = palette();
    auto& g = *graphics_;
    if (!g.begin(g.surface, c)) return false;
    auto* dc = g.target();
    const float width = g.dip(width_), head = g.dip(viewport_.top);
    // Input and tooltips share these same pixel rectangles. Only the final
    // conversion to Direct2D coordinates uses fractional DIPs.
    auto box = [&](RECT r) {
        return D2D1::RectF(g.dip(r.left), g.dip(r.top), g.dip(r.right), g.dip(r.bottom));
    };
    auto center = [](D2D1_RECT_F r) {
        return D2D1::Point2F((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    };
    const int targetButton = hover_ >= 0 ? hover_ : focus_;
    const bool linked = targetButton >= 0 && targetButton < count &&
                        (targetButton % Columns == Name || GetKeyState(VK_CONTROL) < 0);
    auto hot = [&](int i) {
        return targetButton == i || (linked && i < count && i / Columns == targetButton / Columns);
    };
    auto highlight = [&](int i) {
        if (!hot(i)) return;
        auto rect = buttons_[i].rect;
        const bool name = i < count && i % Columns == Name;
        if (i < count) InflateRect(&rect, name ? px(3) : -px(7), -px(2));
        const auto bounds = box(rect);
        if (!name) g.rounded(bounds, g.highlightCorner, c.hover);
        if (i == focus_)
            dc->DrawRoundedRectangle(D2D1::RoundedRect(bounds, g.highlightCorner, g.highlightCorner),
                                     g.ink(c.accent), 1.f);
    };

    g.icon(SwitcherIcon, 27, head / 2, 22, c.accent);
    // A progress or error message replaces the title without moving the list.
    g.label({47, 0, g.dip(buttons_[count].rect.left) - 4, head},
            statusText_ ? statusText_ : s.title, c.text, statusText_ ? nullptr : g.title.Get());
    for (int i : {count, count + 1}) {
        highlight(i);
        const auto pt = center(box(buttons_[i].rect));
        g.icon(i == count ? RefreshIcon : SettingsIcon, pt.x, pt.y, 16, c.text);
    }
    dc->FillRectangle({1, head-1, width-1, head}, g.ink(c.border));

    dc->PushAxisAlignedClip({1, head, width-1, g.dip(height_)-1}, D2D1_ANTIALIAS_MODE_ALIASED);
    D2D1_MATRIX_3X2_F frame;
    dc->GetTransform(&frame);
    dc->SetTransform(D2D1::Matrix3x2F::Translation(0, -g.dip(offset_)) * frame);
    if (status_ != Status::Ready) {
        g.label(box(viewport_), status_ == Status::Loading ? s.loading : s.offline,
                c.muted, g.centered.Get());
    } else {
        auto mark = [&](int button, bool active) {
            highlight(button);
            const auto pt = center(box(buttons_[button].rect));
            if (active) {
                dc->FillEllipse(D2D1::Ellipse(pt, 8, 8), g.ink(c.accent));
                g.icon(5, pt.x, pt.y, 12, c.onAccent);
            } else {
                dc->DrawEllipse(D2D1::Ellipse(pt, 7.4f, 7.4f),
                                g.ink(hot(button) ? c.accent : c.ring), 1.2f);
            }
        };
        int index = 0;
        size_t group = 0;
        for (Flow flow : {Flow::Playback, Flow::Recording}) {
            const bool output = flow == Flow::Playback;
            const auto& endpoints = snapshot_.get(flow);
            const int top = headings_[group++], end = top + px(headingHeight);
            if (!output) {
                const float y = g.dip(top - px(7));
                dc->FillRectangle({16, y, width-16, y+1}, g.ink(c.border));
            }
            const auto name = box(cell(Name, top, end));
            g.icon(output ? 0 : 2, 24, center(name).y, 16, c.accent);
            g.label({40, name.top, name.right, name.bottom}, output ? s.playback : s.recording,
                    c.text, g.heading.Get());
            g.label(box(cell(Primary, top, end)), s.primary, c.muted, g.small.Get());
            g.label(box(cell(Comms, top, end)), s.communications, c.muted, g.small.Get());
            if (endpoints.devices.empty())
                g.label(box({px(16), end, width_, end + px(rowHeight)}), s.empty, c.muted);
            for (const auto& device : endpoints.devices) {
                const RECT& row = buttons_[index].rect;
                if (row.bottom > offset_ + viewport_.top && row.top < offset_ + viewport_.bottom) {
                    if (focus_ == index) highlight(index);
                    g.label(box(row), device.name.c_str(), targetButton == index ? c.accent : c.text);
                    mark(index + Primary, device.id == endpoints.primary);
                    mark(index + Comms, device.id == endpoints.communications);
                }
                index += Columns;
            }
        }
    }
    dc->SetTransform(frame);
    dc->PopAxisAlignedClip();
    if (maxScroll_ > 0) {
        const int track = viewport_.bottom - viewport_.top - px(6);
        const int thumb = std::max(px(16), MulDiv(track, track, maxScroll_ + track));
        const int top = viewport_.top + MulDiv(offset_, track - thumb, maxScroll_);
        g.rounded({width-6, g.dip(top), width-3, g.dip(top+thumb)}, 1.5f, c.ring);
    }
    return g.end() && g.surface.present(window_);
}

} // namespace ads
