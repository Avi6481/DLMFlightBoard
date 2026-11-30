#pragma once

namespace UI::Panels
{
    struct TickerStyle
    {
        uint32_t Background;
        uint32_t Border;
        uint32_t Text;
        uint32_t Separator; // the dot between items

        float Speed;     // px per second the text crawls
        float Gap;       // between items
        float FadeWidth; // soft edges, so text slides in and out instead of being cut

        float TagHeight;
        float TagPaddingX;
        float TagGap; // between a tag and its text
    };

    extern TickerStyle g_TickerStyle;

    void InitializeTickerStyle();
}
