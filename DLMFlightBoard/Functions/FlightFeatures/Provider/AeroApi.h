#pragma once
// Optional FlightAware AeroAPI v4 source: GET /airports/{id}/flights returns the airport's
// scheduled, en-route and recent flights with scheduled / estimated / actual times.

namespace Features::Flights
{
    struct ProviderFlight
    {
        std::string Id;       // fa_flight_id
        std::string Ident;    // e.g. PAG4330
        std::string Callsign; // what ADS-B shows (atc_ident, else ident_icao)
        std::string Registration, AircraftType;
        std::string Origin, Destination; // ICAO or local codes
        std::wstring OriginCity, DestinationCity;
        // The whole trip that day under this flight number, e.g. CDT9 CYTS CYYB CYYZ (empty = this leg only).
        std::vector<std::string> Stops;
        double SchedOut = 0, EstOut = 0, ActOut = 0; // departure: gate times, actual = wheels-up
        double SchedIn = 0, EstIn = 0, ActIn = 0;    // arrival: gate times, actual = touchdown
        bool Cancelled = false, Diverted = false;
        int Progress = -1;
        std::string Status;
    };

    struct AeroApiHealth
    {
        bool Enabled = false;
        double LastOk = 0;
        std::wstring Error;
        int CallsToday = 0, Budget = 0;
    };

    bool ParseAeroApiFlights(const std::string& body, std::vector<ProviderFlight>& out, std::string* err);
    double ParseIsoUtc(const std::string& s); // "2026-11-12T15:23:00Z" -> epoch, 0 if empty/bad
}

namespace Features::Flights::AeroApi
{
    void Start();
    void Stop();
    bool LoadFile(const std::wstring& path, std::wstring& err); // offline test data
    // True when data newer than `version` exists; fills `out` and updates `version`.
    bool Take(uint64_t& version, std::vector<ProviderFlight>& out);
    AeroApiHealth Health();
    void Tick(); // hands new flights to the tracker
}
