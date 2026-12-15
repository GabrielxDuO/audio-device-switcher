#pragma once

#include "model.h"
#include "drawing.h"

#include <array>
#include <optional>

namespace ads {

// The same top-level window owns the tray icon and the transient flyout.
// Only the UI thread touches the panel or the snapshot it displays.
class Panel {
public:
    Panel(HWND window, const Snapshot& snapshot);
    ~Panel();
    bool show(RECT anchor, bool keyboard);
    void hide();
    void update(Status status, const wchar_t* statusText, bool devicesChanged = false);
    bool paint();
    void print(HDC dc) const;
    bool contains(POINT screen) const;
    Command input(UINT message, WPARAM wParam, LPARAM lParam);

private:
    struct Button {
        RECT rect;
        Command command;
        std::wstring tip;
    };

    // Device rows have three independent targets in reading order.
    enum Column { Name, Primary, Comms, Columns };
    static constexpr int rowHeight = 34, headingHeight = 26, rightInset = 8;
    int px(int value) const { return MulDiv(value, dpi_, 96); }
    RECT cell(Column column, int top, int bottom) const;
    int deviceButtons() const { return static_cast<int>(buttons_.size()) - 2; }
    bool layout();
    void scroll(int offset);
    void clearTips();
    void tooltips();
    int hit(POINT point) const;
    void focus(int target);

    struct Graphics : FlyoutRenderer {
        FlyoutSurface surface;
        Format title, heading, small, centered;
    };

    HWND window_, tips_ = nullptr;
    std::optional<Graphics> graphics_;
    const Snapshot& snapshot_;
    Status status_ = Status::Loading;
    const wchar_t* statusText_ = nullptr;
    RECT anchor_{}, viewport_{};
    int dpi_ = 96, width_ = 0, height_ = 0;
    int offset_ = 0, maxScroll_ = 0, wheel_ = 0;
    std::array<int, 2> headings_{};
    std::vector<Button> buttons_;
    int hover_ = -1, focus_ = -1, pressed_ = -1;
};

} // namespace ads
