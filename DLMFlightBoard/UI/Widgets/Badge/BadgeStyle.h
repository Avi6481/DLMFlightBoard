#pragma once

namespace UI::Widgets
{
    struct BadgeStyle
    {
        float Rounding;
        float PaddingX;
        float TintAlpha; // a tag's fill is its own colour at this strength
    };

    extern BadgeStyle g_BadgeStyle;

    void InitializeBadgeStyle();
}
