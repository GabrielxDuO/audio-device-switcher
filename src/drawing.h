#pragma once

#include "theme.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

namespace ads {

// Both popups use a premultiplied bitmap. Only the body participates in
// placement and hit testing. The transparent perimeter holds the shadow.
struct FlyoutSurface {
    static constexpr int shadow = 12; // DIPs
    RECT bounds{}; // Screen pixels, excluding shadow.
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    SIZE pixels{};

    FlyoutSurface() = default;
    ~FlyoutSurface();
    FlyoutSurface(const FlyoutSurface&) = delete;
    FlyoutSurface& operator=(const FlyoutSurface&) = delete;

    bool resize(SIZE size);
    bool present(HWND window);
    void print(HDC dest) const;
};

class FlyoutRenderer {
public:
    using Format = Microsoft::WRL::ComPtr<IDWriteTextFormat>;
    static constexpr float corner = 9, highlightCorner = 5;
    bool init(UINT dpi);
    bool format(Format& out, float size, DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_TEXT_ALIGNMENT alignment = DWRITE_TEXT_ALIGNMENT_LEADING) const;
    float textWidth(const wchar_t* text) const;
    float dip(int pixels) const { return pixels * 96.f / dpi_; }

    bool begin(FlyoutSurface& surface, const Colors& colors) const;
    bool end() const { return SUCCEEDED(target_->EndDraw()); }
    ID2D1DCRenderTarget* target() const { return target_.Get(); }
    ID2D1Brush* ink(COLORREF color) const;
    void rounded(D2D1_RECT_F box, float radius, COLORREF color) const;
    void label(D2D1_RECT_F box, const wchar_t* text, COLORREF color,
               IDWriteTextFormat* font = nullptr) const;
    void icon(int symbol, float cx, float cy, float size, COLORREF color) const;

private:
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID2D1Factory> factory_;
    Ptr<IDWriteFactory> write_;
    Format body_;
    Ptr<ID2D1DCRenderTarget> target_;
    Ptr<ID2D1SolidColorBrush> brush_;
    Ptr<ID2D1StrokeStyle> stroke_;
    UINT dpi_ = 96;
};

} // namespace ads
