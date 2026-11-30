#pragma once

// The surfaces everything else is drawn on.
namespace UI::Panels
{
    void InitializeBackground();
    void ReleaseBackground();

    void DrawBackground();      // the whole screen
    void DrawBoardBackground(); // the flight board's panel, with its shadow on the map
    void DrawRoadsBackground(); // the roads band
    void DrawNightBackground();
}
