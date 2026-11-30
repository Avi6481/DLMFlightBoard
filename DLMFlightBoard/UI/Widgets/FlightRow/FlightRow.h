#pragma once
#include "FlightRowStyle.h"
#include "Functions/FlightFeatures/FlightTypes.h"

// A scheduled departure:
//   PAG 4331     NORTH BAY → TORONTO     15:05   15:05   [ ON TIME ]
//   Dash 8-300   Inbound PAG 4330 ...            ON TIME · IN 25 MIN
// Rows remember themselves between frames: they glide when the list re-sorts, fade and rise in,
// fade out, and cross-fade a status or a time that changes.
namespace UI::Widgets
{
    // Where the columns start, so a view can put headings above them.
    struct FlightRowColumns
    {
        float Flight;
        float Place;
        float PlaceWidth;
        float Sched;
        float Est;
        float Status;
        float Right;
    };

    FlightRowColumns GetFlightRowColumns();

    void BeginFlightRows();                                          // every row is gone until it is named again
    void FlightRow(const Features::Flights::BoardRow& row, float y); // `y` is measured from the top of the list
    void EndFlightRows();                                            // moves and fades them all one frame on
    bool HasFlightRows();                                            // some are still on screen (maybe fading out)
    void DrawFlightRows(float top);
    void ResetFlightRows();
}
