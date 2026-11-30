#pragma once

// The crawl along the bottom of the screen:
//   [ROADS] No closures or collisions on the roads home right now  •  [CBC NEWS] Headline ...
// What it says comes from Functions/NewsFeatures/Ticker.
namespace UI::Panels
{
    void InitializeTicker();
    void ReleaseTicker();
    void DrawTicker();
}
