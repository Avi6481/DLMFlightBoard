#include "Common.hpp"
#include "Draw.h"
#include "Status.h"

#include "App/Renderer.h"

namespace UI::Core
{
    static ComPtr<ID2D1SolidColorBrush> s_Brush;
    static ComPtr<ID2D1DeviceContext1> s_Context1;
    static std::vector<D2D1_MATRIX_3X2_F> s_Transforms;

    bool CreateDrawResources()
    {
        if (s_Brush)
            return true;

        if (FAILED(Context()->CreateSolidColorBrush(Color(0xFFFFFF), &s_Brush)))
            return false;

        Context()->QueryInterface(IID_PPV_ARGS(&s_Context1));
        return true;
    }

    void ReleaseDrawResources()
    {
        s_Brush.Reset();
        s_Context1.Reset();
        s_Transforms.clear();
    }

    ID2D1DeviceContext* Context()
    {
        return App::g_Renderer.Context();
    }

    ID2D1DeviceContext1* Context1()
    {
        return s_Context1.Get();
    }

    ID2D1Factory1* Factory()
    {
        return App::g_Renderer.Factory();
    }

    ID2D1SolidColorBrush* Brush(D2D1_COLOR_F color)
    {
        s_Brush->SetColor(color);
        return s_Brush.Get();
    }

    D2D1_COLOR_F Color(uint32_t rgb, float alpha)
    {
        return D2D1::ColorF(rgb, alpha);
    }

    D2D1_COLOR_F Fade(D2D1_COLOR_F color, float alpha)
    {
        color.a *= alpha;
        return color;
    }

    float Pixel()
    {
        return 96.f / g_Status.Dpi;
    }

    float Snap(float value)
    {
        const float scale = g_Status.Dpi / 96.f;
        return std::round(value * scale) / scale;
    }

    void RectFilled(D2D1_RECT_F rect, D2D1_COLOR_F color, float rounding)
    {
        if (rounding > 0.f)
            Context()->FillRoundedRectangle(D2D1::RoundedRect(rect, rounding, rounding), Brush(color));
        else
            Context()->FillRectangle(rect, Brush(color));
    }

    void Rect(D2D1_RECT_F rect, D2D1_COLOR_F color, float rounding, float thickness)
    {
        if (rounding > 0.f)
            Context()->DrawRoundedRectangle(D2D1::RoundedRect(rect, rounding, rounding), Brush(color), thickness);
        else
            Context()->DrawRectangle(rect, Brush(color), thickness);
    }

    void Border(D2D1_RECT_F rect, D2D1_COLOR_F color, float rounding)
    {
        const float pixel = Pixel();
        Rect(Deflate(rect, pixel * 0.5f), color, rounding, pixel);
    }

    void Line(D2D1_POINT_2F from, D2D1_POINT_2F to, D2D1_COLOR_F color, float thickness, ID2D1StrokeStyle* stroke)
    {
        Context()->DrawLine(from, to, Brush(color), thickness, stroke);
    }

    void HLine(float x0, float x1, float y, D2D1_COLOR_F color)
    {
        const float scale = g_Status.Dpi / 96.f;
        const float top = std::floor(y * scale) / scale;
        const float height = std::max(1.f, std::round(scale)) / scale;
        Context()->FillRectangle({Snap(x0), top, Snap(x1), top + height}, Brush(color));
    }

    void VLine(float x, float y0, float y1, D2D1_COLOR_F color)
    {
        const float left = Snap(x);
        Context()->FillRectangle({left, y0, left + Pixel(), y1}, Brush(color));
    }

    void CircleFilled(D2D1_POINT_2F center, float radius, D2D1_COLOR_F color)
    {
        Context()->FillEllipse(D2D1::Ellipse(center, radius, radius), Brush(color));
    }

    void Circle(D2D1_POINT_2F center, float radius, D2D1_COLOR_F color, float thickness)
    {
        Context()->DrawEllipse(D2D1::Ellipse(center, radius, radius), Brush(color), thickness);
    }

    void Path(ID2D1Geometry* geometry, D2D1_COLOR_F color, float thickness, ID2D1StrokeStyle* stroke)
    {
        if (geometry)
            Context()->DrawGeometry(geometry, Brush(color), thickness, stroke);
    }

    void PathFilled(ID2D1Geometry* geometry, D2D1_COLOR_F color)
    {
        if (geometry)
            Context()->FillGeometry(geometry, Brush(color));
    }

    void PushClip(D2D1_RECT_F rect)
    {
        Context()->PushAxisAlignedClip(rect, D2D1_ANTIALIAS_MODE_ALIASED);
    }

    void PopClip()
    {
        Context()->PopAxisAlignedClip();
    }

    void PushTransform(const D2D1_MATRIX_3X2_F& transform)
    {
        D2D1_MATRIX_3X2_F current;
        Context()->GetTransform(&current);
        s_Transforms.push_back(current);
        Context()->SetTransform(*D2D1::Matrix3x2F::ReinterpretBaseType(&transform) * *D2D1::Matrix3x2F::ReinterpretBaseType(&current));
    }

    void PopTransform()
    {
        if (s_Transforms.empty())
            return;

        Context()->SetTransform(s_Transforms.back());
        s_Transforms.pop_back();
    }
}
