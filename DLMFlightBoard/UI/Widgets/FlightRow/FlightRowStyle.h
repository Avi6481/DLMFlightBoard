#pragma once

namespace UI::Widgets
{
    struct FlightRowStyle
    {
        uint32_t Text;
        uint32_t TextSoft;
        uint32_t Line;
        uint32_t Live;        // the dot beside a flight that ADS-B can see right now
        uint32_t Unscheduled; // a flight that isn't in schedule.json

        float Height;
        float LeftInset;  // from the board's left edge to the first column
        float RightInset; // from the board's right edge to the end of the status pill
        float LiveDotX;   // from the board's left edge
    };

    extern FlightRowStyle g_FlightRowStyle;

    void InitializeFlightRowStyle();
}
