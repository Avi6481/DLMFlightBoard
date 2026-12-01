#pragma once
#include "Functions/FlightFeatures/FlightTypes.h"

// logs\flights.csv: one row per finished flight. Read back at start-up so a restart doesn't
// forget what landed.
namespace Features::Flights::FlightLog
{
    void Append(const FlightState& s);
    std::map<std::string, RestoredFlight> Read(double now);
}
