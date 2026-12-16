#include "check.h"
#include "menu_surface.h"

#include <initializer_list>

int main() {
    using namespace ads;
    CHECK(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)));
    HMENU menu = CreatePopupMenu();
    CHECK(menu);
    for (int i = 0; i < 4; ++i) {
        HMENU group = CreatePopupMenu();
        CHECK(group && AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(group), L"Playback"));
        for (int n = 0; n < 8; ++n)
            CHECK(AppendMenuW(group, n ? MF_STRING : MF_CHECKED, 16+n, L"USB && DAC"));
    }
    CHECK(AppendMenuW(menu, MF_SEPARATOR, 0, nullptr));
    CHECK(AppendMenuW(menu, MF_STRING, 2, L"Refresh"));
    CHECK(AppendMenuW(menu, MF_STRING, 3, L"Settings"));
    CHECK(AppendMenuW(menu, MF_CHECKED, 4, L"Start at sign-in"));
    CHECK(AppendMenuW(menu, MF_SEPARATOR, 0, nullptr));
    CHECK(AppendMenuW(menu, MF_STRING, 5, L"Exit"));

    for (bool dark : {false, true}) {
        for (int dpi : {96, 120, 144, 192}) {
            MenuRenderer renderer;
            CHECK(renderer.init(dpi, dark));
            MenuSurface s;
            CHECK(s.prepare(menu, false, 720));
            CHECK(s.height == 266 && s.hit(0) == -1 && s.hit(18) == 0 && s.hit(48) == 1);
            CHECK(!s.enabled(4) && s.hit(s.rowTop(4) + 2) == -1 && s.hit(250) == 9);
            s.width = renderer.measure(s);
            CHECK(s.width >= 164 && s.width <= 192);
            // Vertical row changes are immediate. Only diagonal travel towards
            // an actual submenu should keep the previous category selected.
            s.bounds = {100, 40, 300, 306};
            const RECT right{298, 44, 560, 116}, left{-150, 44, 102, 116};
            CHECK(s.movingToChild({200, 64}, {250, 87}, right));
            CHECK(s.movingToChild({200, 64}, {150, 87}, left));
            CHECK(!s.movingToChild({200, 64}, {201, 94}, right));
            CHECK(!s.movingToChild({200, 64}, {200, 94}, left));
            CHECK(!s.movingToChild({200, 64}, {170, 80}, right));
            CHECK(!s.movingToChild({200, 64}, {250, 32}, right));
            s.selected = 0;
            auto px = [dpi](int logical) { return MulDiv(logical, dpi, 96); };
            s.bounds = {0, 0, px(s.width), px(s.height)};
            CHECK(renderer.render(s));
            const auto c = neutralPalette(dark);
            CHECK(GetPixel(s.dc, px(s.shadow + 9), px(s.shadow + 19)) == c.hover);
            CHECK(GetPixel(s.dc, px(s.shadow + 9), px(s.shadow + 49)) == c.surface);
            DIBSECTION dib{};
            CHECK(GetObjectW(s.bitmap, sizeof(dib), &dib) && dib.dsBm.bmBits);
            const auto* pixels = static_cast<const DWORD*>(dib.dsBm.bmBits);
            auto alpha = [&](int x, int y) { return pixels[px(y)*s.pixels.cx + px(x)] >> 24; };
            CHECK(alpha(0,0) == 0 && alpha(s.shadow,s.shadow) < 100);
            CHECK(alpha(s.shadow+9,s.shadow+19) == 255);
            // The shared flyout shadow should fade immediately below the
            // frame, without a solid strip from a fixed vertical offset.
            const int mid = s.shadow + s.width / 2, bottom = s.shadow + s.height;
            CHECK(alpha(mid, bottom) > alpha(mid, bottom + 2));
            CHECK(alpha(mid, bottom + 2) > alpha(mid, bottom + 6));

            CHECK(s.prepare(GetSubMenu(menu, 0), true, 105));
            CHECK(s.visible == 3 && s.count == 8);
            s.first = 5;
            CHECK(s.hit(10) == 5 && s.hit(88) == 7);
            s.width = renderer.measure(s);
            s.bounds = {0, 0, px(s.width), px(s.height)};
            CHECK(renderer.render(s));
        }
    }
    DestroyMenu(menu);
    CoUninitialize();
    return 0;
}
