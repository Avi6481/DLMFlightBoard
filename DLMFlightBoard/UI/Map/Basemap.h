#pragma once

namespace Config
{
    struct Airport;
}

// Everything on the map that never moves (land, lakes, rivers, roads, borders, the routes and
// range rings, town and lake names) is drawn once into a bitmap. A frame just copies it.
namespace UI::Map
{
    void LayoutMap();     // after the screen is laid out again: projection, label spots, a fresh basemap
    void UpdateBasemap(); // builds it when it is missing; call before the frame's BeginDraw
    void DrawBasemap();
    void ReleaseBasemap(); // map colours or the device changed

    // Once a frame, before UpdateBasemap: the map grows to show every airport on today's trips (and
    // shrinks back once they are over), gliding there unless `glide` is false.
    void UpdateMapArea(const std::vector<std::vector<std::string>>& trips, bool glide);
    bool ShowAirport(const Config::Airport& airport); // the usual ones, plus any on today's trips

    // Where names already sit, so flight labels keep clear of them.
    const std::vector<D2D1_RECT_F>& AirportLabelRects();
    const std::vector<D2D1_RECT_F>& PlaceLabelRects();
    D2D1_RECT_F LegendRect();
}
