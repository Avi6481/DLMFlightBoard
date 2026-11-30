#pragma once

namespace UI::Widgets
{
    struct BreakStyle
    {
        uint32_t Text;
        uint32_t Line;

        float LineAlpha;
        float TextGap;      // between the label and the line
        float LabelSpacing; // letter spacing of the label
        float RightSpacing; // letter spacing of the small text on the right

        // When it heads a section of a column:
        float Height;
        float Baseline; // of the label, from the top
        float Inset;    // from the column's edges
    };

    extern BreakStyle g_BreakStyle;

    void InitializeBreakStyle();
}
