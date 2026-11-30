#include "Common.hpp"
#include "Strokes.h"

#include "App/Renderer.h"

namespace UI::Core
{
    Strokes g_Strokes;

    void InitializeStrokes()
    {
        ID2D1Factory1* factory = App::g_Renderer.Factory();

        const float dash[] = {3.f, 3.f};
        const float dashFine[] = {2.f, 2.f};
        const float dots[] = {0.01f, 2.4f};

        factory->CreateStrokeStyle(
            D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f),
            dash, 2, &g_Strokes.Dash);

        factory->CreateStrokeStyle(
            D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f),
            dots, 2, &g_Strokes.Dot);

        factory->CreateStrokeStyle(
            D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND),
            nullptr, 0, &g_Strokes.Round);

        factory->CreateStrokeStyle(
            D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_SOLID, 0.f,
                                         D2D1_STROKE_TRANSFORM_TYPE_FIXED),
            nullptr, 0, &g_Strokes.Fixed);

        factory->CreateStrokeStyle(
            D2D1::StrokeStyleProperties1(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_ROUND, 10.f, D2D1_DASH_STYLE_CUSTOM, 0.f,
                                         D2D1_STROKE_TRANSFORM_TYPE_FIXED),
            dashFine, 2, &g_Strokes.FixedDash);
    }
}
