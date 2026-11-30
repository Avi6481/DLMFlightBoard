#pragma once

namespace UI::Panels
{
    struct HeaderStyle
    {
        uint32_t Background;
        uint32_t Text;
        uint32_t TextSoft;
        uint32_t Accent;

        float AccentLine; // the line along the bottom, in device pixels at 1080p
        float PaddingX;   // the clock from the right edge

        // The emblem: a rounded square with the board's aircraft in it.
        D2D1_RECT_F Emblem;
        float EmblemRounding;
        float EmblemFillAlpha;
        float EmblemBorderAlpha;
        float EmblemBorderSize;
        float EmblemPlaneScale;

        float TitleX;
        float TitleBaseline;
        float SubtitleBaseline;
        float ClockBaseline;
        float DateGap; // between the date and the clock
        float DayBaseline;
        float DateBaseline;
    };

    extern HeaderStyle g_HeaderStyle;

    void InitializeHeaderStyle();
}
