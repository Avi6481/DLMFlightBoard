#pragma once

namespace UI::Widgets
{
    struct HighlightStyle
    {
        uint32_t Color;

        float Fill;   // a faint wash
        float Border; // a faint 1 px outline
        float Rounding;
    };

    extern HighlightStyle g_HighlightStyle;

    void InitializeHighlightStyle();
}
