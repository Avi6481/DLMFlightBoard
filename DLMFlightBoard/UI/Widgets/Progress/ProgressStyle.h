#pragma once

namespace UI::Widgets
{
    struct ProgressStyle
    {
        uint32_t Track;
        uint32_t End; // the dot where the flight is going

        float Thickness;
        float FillAlpha;
        float EndRadius;
        float PlaneScale;

        // The bigger bar on the main card.
        float LargeThickness;
        float LargeFillAlpha;
        float LargeEndRadius;
        float LargePlaneScale;
    };

    extern ProgressStyle g_ProgressStyle;

    void InitializeProgressStyle();
}
