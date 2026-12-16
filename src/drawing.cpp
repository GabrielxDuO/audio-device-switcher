#include "drawing.h"
#include "i18n.h"
#include "menu_icons.h"

namespace ads {
namespace {

D2D1_COLOR_F color(COLORREF c) {
    return {GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f, 1.f};
}

} // namespace

FlyoutSurface::~FlyoutSurface() {
    if (original) SelectObject(dc, original);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
}

bool FlyoutSurface::resize(SIZE size) {
    if (bitmap && size.cx == pixels.cx && size.cy == pixels.cy) return true;
    if (!dc) dc = CreateCompatibleDC(nullptr);
    if (!dc) return false;
    BITMAPINFO info{};
    auto& h = info.bmiHeader;
    h.biSize = sizeof(h);
    h.biWidth = size.cx;
    h.biHeight = -size.cy;
    h.biPlanes = 1;
    h.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP next = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!next) return false;
    auto previous = SelectObject(dc, next);
    if (!previous) {
        DeleteObject(next);
        return false;
    }
    if (bitmap) DeleteObject(bitmap);
    else original = previous;
    bitmap = next;
    pixels = size;
    return true;
}

void FlyoutSurface::print(HDC dest) const {
    if (dc) BitBlt(dest, 0, 0, pixels.cx, pixels.cy, dc, 0, 0, SRCCOPY);
}

bool FlyoutSurface::present(HWND window) {
    const int margin = (pixels.cx - (bounds.right - bounds.left)) / 2;
    POINT dest{bounds.left - margin, bounds.top - margin}, source{};
    BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    return UpdateLayeredWindow(window, nullptr, &dest, &pixels, dc, &source, 0, &blend, ULW_ALPHA);
}

bool FlyoutRenderer::init(UINT dpi) {
    dpi_ = dpi;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(write_.GetAddressOf())))) return false;
    if (!format(body_, 13.f)) return false;
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        static_cast<float>(dpi), static_cast<float>(dpi));
    if (FAILED(factory_->CreateDCRenderTarget(&properties, target_.GetAddressOf()))) return false;
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    const auto pen = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
        D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
    return SUCCEEDED(factory_->CreateStrokeStyle(pen, nullptr, 0, stroke_.GetAddressOf())) &&
           SUCCEEDED(target_->CreateSolidColorBrush(color(0), brush_.GetAddressOf()));
}

bool FlyoutRenderer::format(Format& out, float size, DWRITE_FONT_WEIGHT weight,
                            DWRITE_TEXT_ALIGNMENT alignment) const {
    if (FAILED(write_->CreateTextFormat(strings().font, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
              DWRITE_FONT_STRETCH_NORMAL, size, L"", out.GetAddressOf()))) return false;
    out->SetTextAlignment(alignment);
    out->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    out->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    Ptr<IDWriteInlineObject> ellipsis;
    if (SUCCEEDED(write_->CreateEllipsisTrimmingSign(out.Get(), ellipsis.GetAddressOf()))) {
        const DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        out->SetTrimming(&trim, ellipsis.Get());
    }
    return true;
}

float FlyoutRenderer::textWidth(const wchar_t* text) const {
    Ptr<IDWriteTextLayout> layout;
    DWRITE_TEXT_METRICS metrics{};
    if (FAILED(write_->CreateTextLayout(text, lstrlenW(text), body_.Get(), 32768, 40,
               layout.GetAddressOf())) || FAILED(layout->GetMetrics(&metrics))) return 0;
    return metrics.width;
}

ID2D1Brush* FlyoutRenderer::ink(COLORREF value) const {
    brush_->SetColor(color(value));
    return brush_.Get();
}

void FlyoutRenderer::rounded(D2D1_RECT_F box, float radius, COLORREF value) const {
    target_->FillRoundedRectangle(D2D1::RoundedRect(box, radius, radius), ink(value));
}

void FlyoutRenderer::label(D2D1_RECT_F box, const wchar_t* text, COLORREF value,
                           IDWriteTextFormat* font) const {
    target_->DrawText(text, lstrlenW(text), font ? font : body_.Get(), box, ink(value),
                      D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void FlyoutRenderer::icon(int symbol, float cx, float cy, float size, COLORREF value) const {
    drawMenuIcon(factory_.Get(), target_.Get(), ink(value), stroke_.Get(), symbol, cx, cy, size);
}

bool FlyoutRenderer::begin(FlyoutSurface& s, const Colors& colors) const {
    const int margin = MulDiv(s.shadow, dpi_, 96);
    const auto& body = s.bounds;
    const int w = body.right - body.left, h = body.bottom - body.top;
    if (!s.resize({w + 2 * margin, h + 2 * margin})) return false;
    RECT bounds{0, 0, s.pixels.cx, s.pixels.cy};
    if (FAILED(target_->BindDC(s.dc, &bounds))) return false;
    target_->BeginDraw();
    target_->Clear(D2D1::ColorF(0, 0.f));
    target_->SetTransform(D2D1::Matrix3x2F::Translation(dip(margin), dip(margin)));

    // Keep the frame aligned to the actual pixel bounds at fractional DPI.
    const float width = dip(w), height = dip(h);
    // Grow the downward offset with the blur so the shadow starts fading
    // at the bottom edge too. Linearly decreasing weights give a quadratic fade.
    for (int i = s.shadow; i > 0; --i) {
        const float spread = i - .25f; // Antialias between rows at 200% DPI.
        const float d = spread * .8f, offset = spread - d;
        const float weight = 1.f - (i - .5f) / s.shadow;
        brush_->SetColor({0, 0, 0, .24f * weight / s.shadow});
        target_->FillRoundedRectangle(D2D1::RoundedRect({-d, offset-d, width+d, height+spread},
                                      corner+d, corner+d), brush_.Get());
    }
    rounded({0, 0, width, height}, corner, colors.dark ? RGB(68,68,68) : RGB(222,222,222));
    rounded({1, 1, width-1, height-1}, corner-1, colors.surface);
    return true;
}

} // namespace ads
