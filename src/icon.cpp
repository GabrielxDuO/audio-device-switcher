#include "icon.h"
#include "resource.h"

#include <algorithm>
#include <commctrl.h>

namespace ads {
namespace {

constexpr int sourceSize = 128;

bool useThinTrayIcon() {
    // Windows 10 and 11 both report version 10.0. Match the lighter tray
    // glyphs starting with the first Windows 11 build.
    OSVERSIONINFOEXW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    version.dwBuildNumber = 22000;
    return VerifyVersionInfoW(&version, VER_BUILDNUMBER,
        VerSetConditionMask(0, VER_BUILDNUMBER, VER_GREATER_EQUAL)) != FALSE;
}

BYTE strokeAlpha(const RGBQUAD* pixel, int size, bool thin) {
    const BYTE original = pixel->rgbReserved;
    if (!thin || !original) return original;
    // Thin the outline by one source pixel per edge before downsampling.
    BYTE alpha = original;
    for (int row = -1; row <= 1; ++row)
        for (int col = -1; col <= 1; ++col)
            alpha = std::min(alpha, pixel[row * sourceSize + col].rgbReserved);
    // Keep the arrowheads legible at 100% and 125% scaling.
    return size <= 20 ? (2 * alpha + original) / 3 : alpha;
}

BYTE coverage(const RGBQUAD* source, int size, int x, int y, bool thin) {
    // The centered crop leaves room for the 3x3 filter on all four sides.
    constexpr int width = 118, height = 108;
    static_assert(width <= sourceSize - 2 && height <= sourceSize - 2);
    // In units of 1/size of a source pixel, the footprint of every output
    // pixel is an integer rectangle. Weight partial overlaps at both edges.
    const int left = (sourceSize - width) / 2 * size + x * width;
    const int top = (sourceSize - height) / 2 * size + y * height;
    int sum = 0;
    for (int sy = top / size; sy * size < top + height; ++sy) {
        const int dy = std::min((sy + 1) * size, top + height) - std::max(sy * size, top);
        for (int sx = left / size; sx * size < left + width; ++sx) {
            const int dx = std::min((sx + 1) * size, left + width) - std::max(sx * size, left);
            sum += dx * dy * strokeAlpha(source + sy * sourceSize + sx, size, thin);
        }
    }
    return static_cast<BYTE>((sum + width * height / 2) / (width * height));
}

HICON scaleIcon(HBITMAP source, int size, COLORREF color) {
    constexpr int count = sourceSize * sourceSize;
    const int stride = (size + 15) / 16 * 2; // Word-aligned monochrome mask.
    const size_t bytes = count * sizeof(RGBQUAD) + size * stride;
    auto* pixels = static_cast<RGBQUAD*>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, bytes));
    if (!pixels) return nullptr;
    auto* mask = reinterpret_cast<BYTE*>(pixels + count);
    BITMAPINFO bitmap{};
    auto& header = bitmap.bmiHeader;
    header.biSize = sizeof(header);
    header.biWidth = sourceSize;
    header.biHeight = -sourceSize;
    header.biPlanes = 1;
    header.biBitCount = 32;
    HDC dc = GetDC(nullptr);
    HICON result = nullptr;
    if (dc && GetDIBits(dc, source, 0, sourceSize, pixels, &bitmap, DIB_RGB_COLORS) == sourceSize) {
        header.biWidth = size;
        header.biHeight = -size;
        header.biSizeImage = 0;
        void* data = nullptr;
        ICONINFO info{};
        info.fIcon = TRUE;
        info.hbmColor = CreateDIBSection(dc, &bitmap, DIB_RGB_COLORS, &data, nullptr, 0);
        if (info.hbmColor) {
            const bool thin = useThinTrayIcon();
            auto* out = static_cast<RGBQUAD*>(data);
            for (int y = 0; y < size; ++y) {
                for (int x = 0; x < size; ++x) {
                    const BYTE a = coverage(pixels, size, x, y, thin);
                    // Shell_NotifyIcon expects premultiplied BGRA.
                    auto tint = [a](BYTE value) { return static_cast<BYTE>((value * a + 127) / 255); };
                    *out++ = {tint(GetBValue(color)), tint(GetGValue(color)), tint(GetRValue(color)), a};
                    if (!a) mask[y * stride + x / 8] |= 0x80 >> (x % 8);
                }
            }
            info.hbmMask = CreateBitmap(size, size, 1, 1, mask);
            if (info.hbmMask) {
                result = CreateIconIndirect(&info);
                DeleteObject(info.hbmMask);
            }
            DeleteObject(info.hbmColor);
        }
    }
    if (dc) ReleaseDC(nullptr, dc);
    HeapFree(GetProcessHeap(), 0, pixels);
    return result;
}

} // namespace

HICON AppIcon::get(int size, COLORREF color) {
    if (size <= 0 || (icon_ && size == size_ && color == color_)) return icon_;
    auto load = [](int side) {
        HICON icon = nullptr;
        return SUCCEEDED(LoadIconWithScaleDown(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP),
                                               side, side, &icon)) ? icon : nullptr;
    };
    HICON next = nullptr;
    if (HICON source = load(sourceSize)) {
        ICONINFO info{};
        if (GetIconInfo(source, &info)) {
            if (info.hbmColor && size <= sourceSize) next = scaleIcon(info.hbmColor, size, color);
            DeleteObject(info.hbmColor);
            DeleteObject(info.hbmMask);
        }
        DestroyIcon(source);
    }
    if (!next) {
        next = load(size);
        if (!next) return icon_;
        color = CLR_INVALID; // Retry tinting on the next refresh.
    }
    if (icon_) DestroyIcon(icon_);
    icon_ = next;
    size_ = size;
    color_ = color;
    return icon_;
}

} // namespace ads
