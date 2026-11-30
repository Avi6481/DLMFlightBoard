#pragma once

namespace UI::Core
{
    // Line styles shared by the map and the widgets. "Fixed" ones keep their width when the
    // shape they outline is scaled.
    struct Strokes
    {
        ComPtr<ID2D1StrokeStyle1> Dash;
        ComPtr<ID2D1StrokeStyle1> Dot;
        ComPtr<ID2D1StrokeStyle1> Round;
        ComPtr<ID2D1StrokeStyle1> Fixed;
        ComPtr<ID2D1StrokeStyle1> FixedDash;
    };

    extern Strokes g_Strokes;

    void InitializeStrokes();
}
