#pragma once
#include "Rects.h"
#include "Strokes.h"

namespace UI::Core
{
    bool CreateDrawResources(); // once per device
    void ReleaseDrawResources();

    ID2D1DeviceContext* Context();
    ID2D1DeviceContext1* Context1(); // for shapes tessellated once on the GPU; null on drivers without them
    ID2D1Factory1* Factory();
    ID2D1SolidColorBrush* Brush(D2D1_COLOR_F color);

    D2D1_COLOR_F Color(uint32_t rgb, float alpha = 1.f);
    D2D1_COLOR_F Fade(D2D1_COLOR_F color, float alpha);

    float Pixel();           // one device pixel, in DIPs
    float Snap(float value); // onto the device pixel grid: sub-pixel edges and text look soft

    void RectFilled(D2D1_RECT_F rect, D2D1_COLOR_F color, float rounding = 0.f);
    void Rect(D2D1_RECT_F rect, D2D1_COLOR_F color, float rounding = 0.f, float thickness = 1.f);
    void Border(D2D1_RECT_F rect, D2D1_COLOR_F color, float rounding = 0.f); // one device pixel, drawn inside the edge

    void Line(D2D1_POINT_2F from, D2D1_POINT_2F to, D2D1_COLOR_F color, float thickness = 1.f, ID2D1StrokeStyle* stroke = nullptr);
    void HLine(float x0, float x1, float y, D2D1_COLOR_F color); // one device pixel, exactly on the grid
    void VLine(float x, float y0, float y1, D2D1_COLOR_F color);

    void CircleFilled(D2D1_POINT_2F center, float radius, D2D1_COLOR_F color);
    void Circle(D2D1_POINT_2F center, float radius, D2D1_COLOR_F color, float thickness = 1.f);

    void Path(ID2D1Geometry* geometry, D2D1_COLOR_F color, float thickness = 1.f, ID2D1StrokeStyle* stroke = nullptr);
    void PathFilled(ID2D1Geometry* geometry, D2D1_COLOR_F color);

    void PushClip(D2D1_RECT_F rect);
    void PopClip();

    // Draws what follows moved, turned or scaled, on top of whatever transform is already set.
    void PushTransform(const D2D1_MATRIX_3X2_F& transform);
    void PopTransform();
}
