#pragma once
#include <string>
#include <vector>

#include "Core/Common/Common.h"
#include "Core/Config/Config.h"
#include "Core/Common/Geo.h"
#include "Core/Flights/Traffic.h"

namespace Core::Flights
{

// --demo: a replay of a real day at the mine (Thursday 12 Nov 2026, every PAG leg with its
// recorded takeoff and landing time, from FlightAware). Aircraft positions are simulated along
// the route between those times, and reported the way the live ADS-B feed really sees them:
// nothing on the ground, and nothing inside the coverage gap around the strip (within ~25 NM
// and below ~11,000 ft). The schedule, weather, alerts, northern lights and roads are the real
// ones, so the board behaves exactly as it would on that day.
class DemoWorld {
public:
    static LocalDate ReplayDay();          // the recorded day
    static int DefaultStartMinutes();      // 14:40, PAG 4120 inbound, PAG 4331 about to leave
    void Build(const Config::Settings& s);
    // Aircraft as the ADS-B feed would report them at time `now`.
    std::vector<Aircraft> Sample(double now) const;
    double FirstTakeoff() const;

private:
    struct Plan {
        std::string hex, callsign, type;
        Geo::LL from, to;
        double fromElev = 0, toElev = 0;
        double takeoff = 0, landing = 0;  // epochs, from the recording
        double cruiseKt = 260, cruiseAlt = 15000;
    };
    struct Kin {
        bool airborne = false;
        Geo::LL pos;
        double alt = 0, gs = 0, track = 0, vs = 0;
    };
    Kin State(const Plan& p, double t) const;
    double FlightTime(const Plan& p) const;
    std::vector<Plan> plans_;
    Geo::LL home_;
};
}
