#pragma once
#include "Functions/Globals/Tone.h"

// The small print in the corner of the map: is tracking live, and where the data comes from.
namespace Features::Flights::FeedStatus
{
    struct Line
    {
        std::wstring Text; // "LIVE  ·  3 S AGO"
        Tone Tone = Tone::Neutral;
        bool Pulse = false; // the dot breathes while tracking is live
    };

    Line Current(double now);
    std::wstring Attribution(); // "MAP NATURAL EARTH  ·  ADS-B ADSB.LOL (ODBL)  ·  ROADS ONTARIO 511"
}
