#pragma once
// Optional FlightAware AeroAPI v4 source: GET /airports/{id}/flights returns the airport's
// scheduled, en-route and recent flights with scheduled / estimated / actual times.
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Core/Config/Config.h"

namespace Core::Flights
{

struct ProviderFlight {
    std::string id;            // fa_flight_id
    std::string ident;         // e.g. PAG4330
    std::string callsign;      // what ADS-B shows (atc_ident, else ident_icao)
    std::string registration, aircraftType;
    std::string origin, destination;          // ICAO or local codes
    std::wstring originCity, destinationCity;
    double schedOut = 0, estOut = 0, actOut = 0;  // departure: gate times, actual = wheels-up
    double schedIn = 0, estIn = 0, actIn = 0;     // arrival: gate times, actual = touchdown
    bool cancelled = false, diverted = false;
    int progress = -1;
    std::string status;
};

bool ParseAeroApiFlights(const std::string& body, std::vector<ProviderFlight>& out, std::string* err);
double ParseIsoUtc(const std::string& s);  // "2026-11-12T15:23:00Z" -> epoch, 0 if empty/bad

struct AeroApiHealth {
    bool enabled = false;
    double lastOk = 0;
    std::wstring error;
    int callsToday = 0, budget = 0;
};

class AeroApiPoller {
public:
    ~AeroApiPoller() { Stop(); }
    void Start(const Config::Settings& s);
    void Stop();
    bool LoadFile(const std::wstring& path, std::wstring& err);  // offline test data
    // True when data newer than `version` exists; fills `out` and updates `version`.
    bool Take(uint64_t& version, std::vector<ProviderFlight>& out) const;
    AeroApiHealth Health() const;

private:
    void Run();
    bool FetchOnce();
    void SaveUsage();

    Config::Settings cfg_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
    std::vector<ProviderFlight> data_;
    uint64_t version_ = 0;
    AeroApiHealth health_;
    int usageDay_ = 0;
    double lastCall_ = 0;
};
}
