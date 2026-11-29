#pragma once
// Free extra data for the lounge:
//  - Environment Canada weather alerts (api.weather.gc.ca, collection "weather-alerts")
//  - airline routes for aircraft passing overhead (api.adsbdb.com)
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Core/Config/Config.h"
#include "Core/Common/Geo.h"

namespace Core::Extras
{
    struct WeatherAlert
    {
        std::string Id;              // name|area
        std::wstring Name;           // "Freezing rain warning"
        std::wstring Area;           // "Timmins - Cochrane"
        std::wstring NameFr, AreaFr; // "Avertissement de pluie verglaçante" (from the same feed)
        std::string Type;            // warning / watch / advisory / statement
        std::string Colour;          // red / orange / yellow / none
        double Ends = 0;             // epoch, 0 = unknown
        std::vector<std::vector<Geo::LL>> Rings;
        std::vector<std::string> Airports; // airport codes inside the alert area
        int Severity() const;              // 3 = red / warning ... 0 = statement
    };

    class AlertService
    {
    public:
        ~AlertService()
        {
            Stop();
        }
        void Start(const Config::Settings& s);
        void Stop();
        bool FetchOnce(const Config::Settings& s);
        void SetStatic(const std::vector<WeatherAlert>& a);
        std::vector<WeatherAlert> Snapshot() const;

    private:
        void Run();
        Config::Settings m_Cfg;
        mutable std::mutex m_Mutex;
        std::condition_variable m_Cv;
        bool m_Stop = false;
        std::thread m_Thread;
        std::vector<WeatherAlert> m_Data;
    };

    // NOAA SWPC 3-day planetary K-index forecast (services.swpc.noaa.gov, free, no key).
    struct KpBin
    {
        double T = 0; // start of the 3-hour bin, UTC epoch
        double Kp = 0;
        bool Predicted = false;
    };

    // What the board says about the northern lights for one place.
    struct AuroraOutlook
    {
        int Level = 0;    // 0 nothing to say, 1 possible low in the north, 2 good chance, 3 likely overhead
        double Kp = 0;    // strongest Kp in the dark hours
        double Best = 0;  // start of the strongest 3-hour window
        bool Now = false; // it is dark and the current window already qualifies
        bool ShowBest = false;
    };
    // Thresholds suit ~59 deg geomagnetic latitude (Detour Lake, Timmins): Kp 3 shows low on the
    // northern horizon, Kp 4 well up the sky, Kp 5+ overhead. Clouds can still hide it.
    AuroraOutlook AuroraFor(const std::vector<KpBin>& bins, double now, Geo::LL where, double minKp);

    class AuroraService
    {
    public:
        ~AuroraService()
        {
            Stop();
        }
        void Start();
        void Stop();
        bool FetchOnce();
        void SetStatic(const std::vector<KpBin>& b);
        std::vector<KpBin> Snapshot() const;

    private:
        void Run();
        mutable std::mutex m_Mutex;
        std::condition_variable m_Cv;
        bool m_Stop = false;
        std::thread m_Thread;
        std::vector<KpBin> m_Data;
    };

    class RouteService
    {
    public:
        ~RouteService()
        {
            Stop();
        }
        void Start();
        void Stop();
        // Non-blocking: true when known; otherwise queues a lookup.
        bool Lookup(const std::string& callsign, std::wstring& airline, std::wstring& route);
        void ResolveNow(const std::string& callsign); // blocking (screenshots)
        void Seed(const std::string& callsign, const std::wstring& airline, const std::wstring& route);

    private:
        struct Entry
        {
            bool Done = false, Found = false;
            std::wstring Airline, Route;
        };
        void Run();
        void Fetch(const std::string& callsign);
        std::mutex m_Mutex;
        std::condition_variable m_Cv;
        bool m_Stop = false;
        std::thread m_Thread;
        std::map<std::string, Entry> m_Cache;
        std::deque<std::string> m_Queue;
    };

    bool IsAirlineCallsign(const std::string& cs); // e.g. ACA870, WJA2214
}
