#pragma once

namespace UI::Widgets
{
    struct PillStyle
    {
        float Rounding;
        float FillAlpha;
        float BorderAlpha;
        float LetterSpacing;

        // The bigger pill on the main card.
        float LargeRounding;
        float LargeFillAlpha;
        float LargeBorderAlpha;
        float LargeLetterSpacing;

        float BorderSize;
        float TextOffset; // baseline below the pill's middle
    };

    extern PillStyle g_PillStyle;

    void InitializePillStyle();
}
