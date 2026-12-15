#include "menu_surface.h"

#include <algorithm>
#include <cmath>

namespace ads {
namespace {

struct Caption {
    wchar_t text[512]{};
    Caption(HMENU menu, int index) {
        UINT length = 0;
        GetMenuStringW(menu, index, text, ARRAYSIZE(text), MF_BYPOSITION);
        // USER32 labels escape literal ampersands, DirectWrite does not.
        for (auto p = text; *p; ++p) {
            if (*p == L'&' && p[1] == L'&') ++p;
            text[length++] = *p;
        }
        if (length && IS_HIGH_SURROGATE(text[length - 1])) --length;
        text[length] = 0;
    }
};

} // namespace

int MenuSurface::rowHeight(int index) const {
    if (child || GetSubMenu(menu, index)) return row;
    return GetMenuState(menu, index, MF_BYPOSITION) & MF_SEPARATOR ? divider : row;
}

bool MenuSurface::enabled(int index) const {
    if (index < 0 || index >= count || rowHeight(index) == divider) return false;
    return !(GetMenuState(menu, index, MF_BYPOSITION) & (MF_DISABLED | MF_GRAYED));
}

int MenuSurface::rowTop(int index) const {
    int y = pad;
    for (int i = first; i < index; ++i) y += rowHeight(i);
    return y;
}

int MenuSurface::hit(int y) const {
    y -= pad;
    if (y < 0) return -1;
    for (int i = first; i < first + visible; ++i)
        if ((y -= rowHeight(i)) < 0) return enabled(i) ? i : -1;
    return -1;
}

bool MenuSurface::prepare(HMENU source, bool nested, int maxHeight) {
    menu = source;
    child = nested;
    count = GetMenuItemCount(menu);
    selected = -1;
    first = 0;
    visible = child ? std::min(count, (maxHeight - 2 * pad) / row) : count;
    height = rowTop(visible) + pad;
    return visible > 0 && height <= maxHeight;
}

bool MenuSurface::movingToChild(POINT from, POINT to, const RECT& childBounds) const {
    // Only protect a diagonal crossing through another row if the pointer is
    // travelling towards the near edge of the open submenu. It may open on
    // either side of the parent, or be shifted up by the monitor work area.
    const bool right = childBounds.left > bounds.left;
    const int distance = right ? childBounds.left - from.x : from.x - childBounds.right;
    const int dx = right ? to.x - from.x : from.x - to.x;
    const int dy = to.y - from.y;
    if (distance <= 0 || dx <= 0 || dx * 3 < std::abs(dy)) return false;
    const auto rise = static_cast<long long>(dy) * distance;
    return rise >= static_cast<long long>(childBounds.top - from.y) * dx &&
           rise <= static_cast<long long>(childBounds.bottom - from.y) * dx;
}

bool MenuRenderer::init(UINT dpi, bool dark) {
    colors_ = neutralPalette(dark);
    return FlyoutRenderer::init(dpi);
}

int MenuRenderer::measure(const MenuSurface& surface) const {
    int width = surface.child ? 120 : 164;
    for (int i = 0; i < surface.count; ++i) {
        Caption caption(surface.menu, i);
        if (!*caption.text) continue;
        int space = surface.child ? 52 : GetSubMenu(surface.menu, i) ? 74 : 50;
        width = std::max(width, static_cast<int>(std::ceil(textWidth(caption.text))) + space);
    }
    return std::min(width, 330);
}

bool MenuRenderer::render(MenuSurface& s) const {
    if (!begin(s, colors_)) return false;
    const float width = static_cast<float>(s.width);
    float top = s.pad;
    for (int i = s.first; i < s.first + s.visible; ++i) {
        const int heightDips = s.rowHeight(i);
        const float mid = top + heightDips / 2.f;
        if (heightDips == s.divider) {
            target()->FillRectangle({11,mid-.5f,width-11,mid+.5f}, ink(colors_.border));
        } else {
            if (i == s.selected)
                rounded({4, top, width-4, top+heightDips}, highlightCorner, colors_.hover);
            const auto fg = s.enabled(i) ? colors_.text : colors_.muted;
            const bool category = GetSubMenu(s.menu, i) && i < 4;
            if (category) {
                icon(i, 22, mid, 16, fg);
                icon(4, width-20.5f, mid, 13, fg);
            }
            if (GetMenuState(s.menu, i, MF_BYPOSITION) & MF_CHECKED)
                icon(5, s.child ? 21 : width-21, mid, 14, fg);
            Caption caption(s.menu, i);
            D2D1_RECT_F box{category ? 38.f : s.child ? 37.f : 14.f, top,
                            width - (s.child ? 14.f : 34.f), top + heightDips};
            label(box, caption.text, fg);
        }
        top += heightDips;
    }
    if (s.visible < s.count) {
        float track = static_cast<float>(s.height - 2*s.pad);
        float y = s.pad + track * s.first / s.count;
        rounded({width-4, y, width-2, y+track*s.visible/s.count}, 1, colors_.ring);
    }
    return end();
}

bool MenuRenderer::draw(HWND window, MenuSurface& s) const {
    return render(s) && s.present(window);
}

} // namespace ads
