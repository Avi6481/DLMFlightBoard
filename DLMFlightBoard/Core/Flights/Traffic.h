#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "Core/Config/Config.h"
#include "Core/Common/Geo.h"

namespace Core::Flights
{
    struct TrailPoint
    {
        double Lat, Lon, T, Alt;
    };

    // One aircraft as reported by an ADS-B source (readsb / ADSBx v2 JSON format).
    struct Aircraft
    {
        std::string Hex;      // ICAO 24-bit address, lower case
        std::string Callsign; // trimmed, upper case, e.g. "PAG734"
        std::string Reg;      // e.g. "C-GJVW"
        std::string Type;     // ICAO type, e.g. "DH8C"
        double Lat = 0, Lon = 0, AltFt = 0, Gs = 0, Track = 0, VsFpm = 0;
        bool HasPos = false, HasAlt = false, HasTrack = false, HasGs = false, OnGround = false;
        double PosTime = 0;  // epoch of the last position fix
        double LastSeen = 0; // epoch of the last message of any kind
        std::vector<TrailPoint> Trail;

        Geo::LL Ll() const
        {
            return {Lat, Lon};
        }
        bool Airborne() const
        {
            return !OnGround;
        }
    };

    // Dead-reckons the last fix forward along its track (capped at maxSec).
    Geo::LL PredictPosition(const Aircraft& a, double now, double maxSec = 90);

    std::string NormalizeReg(const std::string& r); // "C-GJVW" -> "CGJVW"

    struct FeedHealth
    {
        double LastOk = 0;   // epoch of last good update (0 = never)
        std::wstring Source; // name of the feed that last succeeded
        std::wstring Error;  // last error (cleared on success)
        int Count = 0;       // aircraft in last response
        bool Demo = false;
    };

    class TrafficStore
    {
    public:
        void Ingest(std::vector<Aircraft>&& batch, const std::wstring& source, double now);
        void ReportError(const std::wstring& source, const std::wstring& err);
        void SetDemo(bool d);
        std::vector<Aircraft> Snapshot() const;
        FeedHealth Health() const;
        void Prune(double now, double maxAgeSec = 900);

    private:
        mutable std::mutex m_Mutex;
        std::unordered_map<std::string, Aircraft> m_Map;
        FeedHealth m_Health;
    };

    bool ParseAdsbJson(const std::string& body, double now, std::vector<Aircraft>& out, std::string* err);

    class FeedPoller
    {
    public:
        ~FeedPoller()
        {
            Stop();
        }
        void Start(const std::vector<Config::FeedConfig>& feeds, TrafficStore* store);
        void Stop();

    private:
        void Run(Config::FeedConfig cfg);
        TrafficStore* m_Store = nullptr;
        std::vector<std::thread> m_Threads;
        std::mutex m_Mutex;
        std::condition_variable m_Cv;
        bool m_Stop = false;
    };
}
