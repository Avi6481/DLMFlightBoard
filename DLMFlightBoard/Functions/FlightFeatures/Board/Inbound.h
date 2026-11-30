#pragma once
#include "Functions/FlightFeatures/FlightTypes.h"

// The words on the main card: the flight on its way to the mine.
namespace Features::Flights::Inbound
{
    std::wstring StageText(int stage); // "ON APPROACH"
    Tone StageTone(int stage);
    std::wstring Countdown(const InboundInfo& flight, double now); // "LANDS IN 22 MIN"
    std::wstring Position(const InboundInfo& flight);              // "156 km away  ·  15,000 FT  ·  429 km/h"
}
