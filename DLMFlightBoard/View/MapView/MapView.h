#pragma once

// The left-hand side of the screen: the corridor between the mine and the airports it flies to.
// MapView.cpp lists the layers bottom to top; each one has its own file.
namespace View::Map
{
    void View();
    void Reset();  // forget what was on screen (the screen was laid out again, or woke up)
    bool Primed(); // false on the first frame after a Reset: things appear in place instead of fading in

    void AlertAreasView();                  // Environment Canada alert areas, shaded
    void DayTracksView();                   // a faint line for every flight in or out today
    void AirportsView();                    // the mine and the airports it flies to
    void PlanesView();                      // aircraft, with their routes and trails, then their labels on top
    void AuroraView();                      // northern lights card, top right, when the odds are real
    float LegendView();                     // what the colours mean; returns where it ends
    void FeedStatusView(float legendRight); // is tracking live, and where the data comes from

    D2D1_RECT_F AuroraCardRect(); // empty when there is nothing to say

    void ResetAlertAreas();
    void ResetDayTracks();
    void ResetPlanes();
}
