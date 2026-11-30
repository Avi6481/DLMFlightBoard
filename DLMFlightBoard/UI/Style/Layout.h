#pragma once

namespace UI::Style
{
    // Where things sit, in DIPs on a canvas that is always 1080 high.
    struct LayoutConfig
    {
        float Width;
        float Height;

        // The regions of the screen, worked out by UpdateLayout.
        float HeaderHeight;
        D2D1_RECT_F Map;
        D2D1_RECT_F Board;
        D2D1_RECT_F Roads;  // full width, under the map and the board
        D2D1_RECT_F Ticker; // along the bottom

        float Padding;  // board content from the board's edges
        float Rounding; // cards; their accent bars bend with it

        float RoadsHeight; // the Ontario 511 band (0 = none)
        float TickerHeight;

        float HeroHeight;    // the main card while a flight is on its way
        float RowHeight;     // a scheduled departure
        float ListRowHeight; // one line in "Coming up" and "Overhead now"
        float SideInset;     // where a departure row's columns start

        float NightDrift;       // px the night screen wanders, so a static clock never burns in
        float NightDriftPeriod; // seconds for one slow loop

        uint32_t Revision; // goes up every time the screen is laid out again
    };

    extern LayoutConfig Layout;

    void InitializeLayout();
    void RequestLayout(); // sizes changed: lay the screen out again on the next frame
    bool UpdateLayout();  // true when the regions moved
}
