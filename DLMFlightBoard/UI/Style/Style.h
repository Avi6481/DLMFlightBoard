#pragma once

namespace UI::Style
{
    struct QuietStyle
    {
        bool CompactEmptyFlights = true;
        float RoadScrollSpeed = 40.f;
        float RoadScrollPauseSeconds = 2.f;
    };

    // Colours by job (0xRRGGBB). Drawing code only ever uses these names.
    struct StyleConfig
    {
        uint32_t Background; // behind everything
        uint32_t Header;     // header bar, map label boxes, notifications
        uint32_t Panel;      // the flight board
        uint32_t PanelLight; // cards on the board
        uint32_t Border;     // dividers and outlines
        uint32_t Shadow;

        uint32_t Text;
        uint32_t TextSoft;
        uint32_t TextDisabled;

        uint32_t Accent; // used sparingly: the flight coming in
        uint32_t Good;
        uint32_t Warn;
        uint32_t Orange; // orange-level weather alerts
        uint32_t Bad;
        uint32_t Early;
        uint32_t Info;
        uint32_t Aurora; // northern lights

        float NightBrightness; // the night screen's text and accents are dimmed to this
        QuietStyle Quiet;
    };

    extern StyleConfig Style;

    void InitializeStyle();
}
