#include "Common.hpp"
#include "Plane.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Style/Style.h"

namespace UI::Widgets
{
    using D2D1::Matrix3x2F;

    static constexpr float OutlineWidth = 3.2f;
    static constexpr float OutlineAlpha = 0.95f;
    static constexpr float DashedFillAlpha = 0.28f;
    static constexpr float DashedWidth = 1.3f;

    static ComPtr<ID2D1PathGeometry> s_Shape;

    // Tessellated once on the GPU instead of every frame.
    static ComPtr<ID2D1GeometryRealization> s_Fill;
    static ComPtr<ID2D1GeometryRealization> s_Outline;
    static float s_RealizedDpi = 0.f;

    bool InitializePlane()
    {
        const D2D1_POINT_2F right[] = {{2.1f, -4.0f}, {14.0f, 2.2f}, {14.0f, 4.6f}, {2.1f, 1.8f}, {1.6f, 9.2f}, {5.6f, 12.0f}, {5.6f, 13.8f}, {0.0f, 12.6f}};

        if (FAILED(Core::Factory()->CreatePathGeometry(&s_Shape)))
            return false;

        ComPtr<ID2D1GeometrySink> sink;
        s_Shape->Open(&sink);
        sink->BeginFigure({0.f, -15.f}, D2D1_FIGURE_BEGIN_FILLED);
        sink->AddBezier(D2D1::BezierSegment({1.3f, -15.f}, {2.1f, -13.6f}, {2.1f, -11.5f}));
        sink->AddLines(right, ARRAYSIZE(right));
        for (int i = ARRAYSIZE(right) - 2; i >= 0; --i)
            sink->AddLine({-right[i].x, right[i].y});
        sink->AddLine({-2.1f, -11.5f});
        sink->AddBezier(D2D1::BezierSegment({-2.1f, -13.6f}, {-1.3f, -15.f}, {0.f, -15.f}));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        return true;
    }

    void ReleasePlane()
    {
        s_Fill.Reset();
        s_Outline.Reset();
        s_RealizedDpi = 0.f;
    }

    static void Realize()
    {
        if (s_RealizedDpi == Core::g_Status.Dpi)
            return;

        s_Fill.Reset();
        s_Outline.Reset();
        s_RealizedDpi = Core::g_Status.Dpi;

        if (ID2D1DeviceContext1* context = Core::Context1())
        {
            const float tolerance = D2D1::ComputeFlatteningTolerance(Matrix3x2F::Identity(), s_RealizedDpi, s_RealizedDpi, 1.5f);
            context->CreateFilledGeometryRealization(s_Shape.Get(), tolerance, &s_Fill);
            context->CreateStrokedGeometryRealization(s_Shape.Get(), tolerance, OutlineWidth, Core::g_Strokes.Round.Get(), &s_Outline);
        }
    }

    void Plane(D2D1_POINT_2F at, float angleDeg, float scale, D2D1_COLOR_F fill, bool outline, bool dashed, float alpha)
    {
        if (alpha <= 0.003f)
            return;

        Realize();
        Core::PushTransform(Matrix3x2F::Scale(scale, scale) * Matrix3x2F::Rotation(angleDeg) * Matrix3x2F::Translation(at.x, at.y));
        fill = Core::Fade(fill, alpha);

        if (outline)
        {
            const D2D1_COLOR_F edge = Core::Color(Style::Style.Header, OutlineAlpha * alpha);
            if (s_Outline && scale >= 0.9f)
                Core::Context1()->DrawGeometryRealization(s_Outline.Get(), Core::Brush(edge));
            else
                Core::Path(s_Shape.Get(), edge, OutlineWidth, Core::g_Strokes.Fixed.Get());
        }

        if (dashed)
        {
            Core::PathFilled(s_Shape.Get(), Core::Fade(fill, DashedFillAlpha));
            Core::Path(s_Shape.Get(), fill, DashedWidth, Core::g_Strokes.FixedDash.Get());
        }
        else if (s_Fill)
            Core::Context1()->DrawGeometryRealization(s_Fill.Get(), Core::Brush(fill));
        else
            Core::PathFilled(s_Shape.Get(), fill);

        Core::PopTransform();
    }
}
