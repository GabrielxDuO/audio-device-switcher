#pragma once

#include "drawing.h"

namespace ads {

struct MenuSurface : FlyoutSurface {
    static constexpr int pad = 4, row = 30, divider = 9;
    HMENU menu = nullptr;
    bool child = false;
    int count = 0, first = 0, visible = 0, selected = -1;
    int width = 0, height = 0; // DIPs

    bool prepare(HMENU source, bool nested, int maxHeight);
    int rowHeight(int index) const;
    int rowTop(int index) const;
    int hit(int y) const;
    bool enabled(int index) const;
    bool movingToChild(POINT from, POINT to, const RECT& childBounds) const;
};

class MenuRenderer : private FlyoutRenderer {
public:
    bool init(UINT dpi, bool dark);
    int measure(const MenuSurface& surface) const;
    bool render(MenuSurface& surface) const;
    bool draw(HWND window, MenuSurface& surface) const;

private:
    Colors colors_{};
};

} // namespace ads
