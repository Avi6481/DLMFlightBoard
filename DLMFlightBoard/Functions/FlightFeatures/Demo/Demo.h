#pragma once
#include "Functions/FlightFeatures/Traffic/Aircraft.h"

// --demo: a replay of a real day at the mine (Thursday 12 Nov 2026, every PAG leg with its
// recorded takeoff and landing time, from FlightAware). Aircraft positions are simulated along
// the route between those times, and reported the way the live ADS-B feed really sees them:
// nothing on the ground, and nothing inside the coverage gap around the strip (within ~25 NM
// and below ~11,000 ft). The schedule, weather, alerts, northern lights and roads are the real
// ones, so the board behaves exactly as it would on that day.
namespace Features::Flights::Demo
{
    extern bool Enabled;

    LocalDate ReplayDay();     // the recorded day
    int DefaultStartMinutes(); // 14:40, PAG 4120 inbound, PAG 4331 about to leave

    void Build();
    std::vector<Aircraft> Sample(double now); // aircraft as the ADS-B feed would report them at `now`
    double FirstTakeoff();

    void Preroll(double now); // fast-forwards the day so the demo opens with history
    void Tick(double now);
}
