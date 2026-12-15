#pragma once

#include <d2d1.h>
#include <wrl/client.h>

namespace ads {

#ifndef ADS_LITE
inline constexpr int RefreshIcon = 6, SettingsIcon = 7, SwitcherIcon = 8;

// Keep the header's circular arcs and fractional coordinates in the original
// 24-unit view box so the narrow gap between the two arrows scales smoothly.
inline void addHeaderIcon(ID2D1GeometrySink* sink, int symbol, float cx, float cy, float size) {
    const float scale = size / 24.f;
    auto point = [&](float x, float y) {
        return D2D1::Point2F(cx + (x - 12) * scale, cy + (y - 12) * scale);
    };
    auto begin = [&](float x, float y) {
        sink->BeginFigure(point(x, y), D2D1_FIGURE_BEGIN_HOLLOW);
    };
    auto line = [&](float x, float y) { sink->AddLine(point(x, y)); };
    auto arc = [&](float x, float y, float radius, D2D1_ARC_SIZE span = D2D1_ARC_SIZE_SMALL) {
        radius *= scale;
        sink->AddArc(D2D1::ArcSegment(point(x, y), D2D1::SizeF(radius, radius), 0,
                                      D2D1_SWEEP_DIRECTION_CLOCKWISE, span));
    };
    if (symbol == RefreshIcon) {
        begin(20.2f, 15.2f);
        arc(20.5f, 9.5f, 8.85f, D2D1_ARC_SIZE_LARGE);
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        begin(20.5f, 3); line(20.5f, 9.5f); line(14, 9.5f);
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    } else if (symbol == SettingsIcon) {
        begin(9.8f, 2);
        line(9.3f, 4.4f); line(7.2f, 5.6f); line(5, 4.9f); line(2.8f, 8.6f);
        line(4.6f, 10.3f); line(4.6f, 13.7f); line(2.8f, 15.4f); line(5, 19.1f);
        line(7.2f, 18.4f); line(9.3f, 19.6f); line(9.8f, 22); line(14.2f, 22);
        line(14.7f, 19.6f); line(16.8f, 18.4f); line(19, 19.1f); line(21.2f, 15.4f);
        line(19.4f, 13.7f); line(19.4f, 10.3f); line(21.2f, 8.6f); line(19, 4.9f);
        line(16.8f, 5.6f); line(14.7f, 4.4f); line(14.2f, 2);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        begin(12, 8.7f);
        arc(12, 15.3f, 3.3f); arc(12, 8.7f, 3.3f);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    } else {
        begin(2, 10);
        arc(3.5f, 8.5f, 1.5f); line(5.5f, 8.5f); line(10, 4.7f);
        arc(11.65f, 5.46f, 1); line(11.65f, 18.54f); arc(10, 19.3f, 1);
        line(5.5f, 15.5f); line(3.5f, 15.5f); arc(2, 14, 1.5f);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        begin(15, 9.25f); line(22, 9.25f); line(18.9f, 6.15f);
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        begin(22, 14.75f); line(15, 14.75f); line(18.1f, 17.85f);
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
}
#endif

// The preview's 24-unit outlines, flattened to fifths of a unit.
// Negative x starts another stroke, zero ends the outline.
inline void drawMenuIcon(ID2D1Factory* factory, ID2D1RenderTarget* target,
                         ID2D1Brush* ink, ID2D1StrokeStyle* stroke,
                         int symbol, float cx, float cy, float size) {
    struct Point {
        signed char x, y;
        constexpr Point(double a = 0, double b = 0)
            : x(static_cast<signed char>(a * 5 + (a < 0 ? -.5 : .5))),
              y(static_cast<signed char>(b * 5 + .5)) {}
    };
    static constexpr Point paths[6][48] = {
        { // Speaker
            {-11,4},{6,8},{3,8},{2.3,8.3},{2,9},{2,15},{2.3,15.7},{3,16},{6,16},{11,20},{11,4},
            {-15,8},{15.9,9.2},{16.4,10.5},{16.6,12},{16.4,13.5},{15.9,14.8},{15,16},
            {-18,5},{19.6,7.1},{20.5,9.4},{20.9,12},{20.5,14.6},{19.6,16.9},{18,19}
        }, { // Phone
            {-4,3},{8,3},{10,8},{7.2,10.3},{8.5,12.2},{10,14},{11.8,15.5},{13.7,16.8},
            {16,14},{21,16},{21,20},{20.1,21},{18.6,21.4},{16.6,21.2},{14.4,20.4},{12,19},
            {9.6,17.3},{7.4,15.4},{5.6,13.3},{4.2,10.9},{3.2,8.5},{2.8,6},{2.8,4.7},{3,3.8},
            {3.4,3.2},{4,3}
        }, { // Microphone
            {-8,6},{8.3,4.5},{9.2,3.2},{10.5,2.3},{12,2},{13.5,2.3},{14.8,3.2},{15.7,4.5},
            {16,6},{16,12},{15.7,13.5},{14.8,14.8},{13.5,15.7},{12,16},{10.5,15.7},
            {9.2,14.8},{8.3,13.5},{8,12},{8,6},
            {-5,11},{5,12},{5.2,13.8},{5.9,15.5},{7.1,16.9},{8.5,18.1},{10.2,18.8},{12,19},
            {13.8,18.8},{15.5,18.1},{16.9,16.9},{18.1,15.5},{18.8,13.8},{19,12},{19,11},
            {-12,19},{12,22},{-8,22},{16,22}
        }, { // Headset
            {-3,14},{3,11},{3.3,8.7},{4.2,6.5},{5.6,4.6},{7.5,3.2},{9.7,2.3},{12,2},
            {14.3,2.3},{16.5,3.2},{18.4,4.6},{19.8,6.5},{20.7,8.7},{21,11},{21,17},
            {20.8,18.3},{20,19.4},{18.9,20.1},{17.3,20.6},{15.3,20.9},{13,21},
            {-3,12.5},{3.4,11.4},{4.5,11},{5.5,11},{6.6,11.4},{7,12.5},{7,16.5},
            {6.6,17.6},{5.5,18},{4.5,18},{3.4,17.6},{3,16.5},{3,12.5},
            {-17,12.5},{17.4,11.4},{18.5,11},{19.5,11},{20.6,11.4},{21,12.5},{21,16.5},
            {20.6,17.6},{19.5,18},{18.5,18},{17.4,17.6},{17,16.5},{17,12.5}
        },
        {{-9,5},{16,12},{9,19}},
        {{-5,12},{9.5,16.5},{19,7}}
    };
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(path.GetAddressOf())) ||
        FAILED(path->Open(sink.GetAddressOf()))) return;
    float width = symbol == 5 ? 2.2f : 1.6f;
    if (symbol >= 0 && symbol < 6) {
        const float scale = size / 120.f;
        bool drawing = false;
        for (auto p : paths[symbol]) {
            if (!p.x) break;
            const D2D1_POINT_2F point{cx + ((p.x < 0 ? -p.x : p.x) - 60) * scale,
                                      cy + (p.y - 60) * scale};
            if (p.x < 0) {
                if (drawing) sink->EndFigure(D2D1_FIGURE_END_OPEN);
                sink->BeginFigure(point, D2D1_FIGURE_BEGIN_HOLLOW);
                drawing = true;
            } else sink->AddLine(point);
        }
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
    }
#ifndef ADS_LITE
    else if (symbol >= RefreshIcon && symbol <= SwitcherIcon) {
        addHeaderIcon(sink.Get(), symbol, cx, cy, size);
        if (symbol == SwitcherIcon) width = 1.75f;
    }
#endif
    if (SUCCEEDED(sink->Close()))
        target->DrawGeometry(path.Get(), ink, width * size / 24.f, stroke);
}

} // namespace ads
