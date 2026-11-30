#pragma once

namespace UI::Widgets
{
    // How a card shows its colour.
    enum class CardAccent
    {
        LeftBar, // a bar down the left edge that wraps the rounded corners
        Border,  // the border takes the colour, faintly
        TopLine, // a line along the top edge
        None
    };

    struct CardStyle
    {
        uint32_t Border;
        uint32_t Shadow;

        float Rounding;
        float AccentBar; // thickness of the left bar
        float AccentBorderAlpha;
        float ShadowAlpha;
        float ShadowOffset;

        CardAccent Accent;
    };

    extern CardStyle g_CardStyle;

    void InitializeCardStyle();
}
