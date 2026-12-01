#pragma once
// Free FlightAware source, no key: the public airport page for the mine lists the flights in and
// out, and each of those flights has its own page with every leg and its exact times. Only flights
// that leave from or land at the mine are looked up.
#include "AeroApi.h"
#include "Functions/FlightFeatures/Traffic/Aircraft.h"

namespace Features::Flights
{
    // Flights on the airport page whose route touches `home`, e.g. {"PAG4100", "PAG4310"}.
    std::vector<std::string> ParseAirportPageIdents(const std::string& html, const std::string& home);
    // The legs on a flight page that leave from or land at `home`.
    bool ParseFlightPageLegs(const std::string& html, const std::string& home, std::vector<ProviderFlight>& out, std::string* err);

    // Where a flight in the air is now, from FlightAware's own track (its receivers reach places the
    // free ADS-B networks don't).
    struct FlightPosition
    {
        std::string Ident, Callsign, Hex, Type, Origin, Destination;
        std::vector<TrailPoint> Track; // oldest first; the last point is where it is now
        double Gs = 0, Heading = -1;
    };
    bool ParseFlightPagePosition(const std::string& html, const std::string& home, FlightPosition& out);
}

namespace Features::Flights::FlightAwareWeb
{
    void Start();
    void Stop();
    AeroApiHealth Health();
    void CheckNow(); // read the airport page and every flight still to come or flying, right away
    // True when FlightAware is running and recently read, so its times can steer the ADS-B feeds.
    bool UpToDate(std::wstring* why);
    void Tick(); // hands new flights to the tracker
}
