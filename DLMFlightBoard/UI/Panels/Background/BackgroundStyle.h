#pragma once

namespace UI::Panels
{
    struct BackgroundStyle
    {
        uint32_t Screen; // behind everything
        uint32_t Board;  // the panel the flight board sits on
        uint32_t Roads;  // the band under the map and the board
        uint32_t Night;  // the whole night screen
        uint32_t Edge;   // 1 px lines where panels meet
        uint32_t Shadow; // the board's shadow falling on the map

        float ShadowWidth;
        float ShadowAlpha;
    };

    extern BackgroundStyle g_BackgroundStyle;

    void InitializeBackgroundStyle();
}
