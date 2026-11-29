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
    struct ProviderFlight
    {
        std::string Id;       // fa_flight_id
        std::string Ident;    // e.g. PAG4330
        std::string Callsign; // what ADS-B shows (atc_ident, else ident_icao)
        std::string Registration, AircraftType;
        std::string Origin, Destination; // ICAO or local codes
        std::wstring OriginCity, DestinationCity;
        double SchedOut = 0, EstOut = 0, ActOut = 0; // departure: gate times, actual = wheels-up
        double SchedIn = 0, EstIn = 0, ActIn = 0;    // arrival: gate times, actual = touchdown
        bool Cancelled = false, Diverted = false;
        int Progress = -1;
        std::string Status;
    };

    bool ParseAeroApiFlights(const std::string& body, std::vector<ProviderFlight>& out, std::string* err);
    double ParseIsoUtc(const std::string& s); // "2026-11-12T15:23:00Z" -> epoch, 0 if empty/bad

    struct AeroApiHealth
    {
        bool Enabled = false;
        double LastOk = 0;
        std::wstring Error;
        int CallsToday = 0, Budget = 0;
    };

    class AeroApiPoller
    {
    public:
        ~AeroApiPoller()
        {
            Stop();
        }
        void Start(const Config::Settings& s);
        void Stop();
        bool LoadFile(const std::wstring& path, std::wstring& err); // offline test data
        // True when data newer than `version` exists; fills `out` and updates `version`.
        bool Take(uint64_t& version, std::vector<ProviderFlight>& out) const;
        AeroApiHealth Health() const;

    private:
        void Run();
        bool FetchOnce();
        void SaveUsage();

        Config::Settings m_Cfg;
        mutable std::mutex m_Mutex;
        std::condition_variable m_Cv;
        bool m_Stop = false;
        std::thread m_Thread;
        std::vector<ProviderFlight> m_Data;
        uint64_t m_Version = 0;
        AeroApiHealth m_Health;
        int m_UsageDay = 0;
        double m_LastCall = 0;
    };
}
