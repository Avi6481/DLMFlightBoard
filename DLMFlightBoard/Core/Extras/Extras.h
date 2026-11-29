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

struct WeatherAlert {
    std::string id;                    // name|area
    std::wstring name;                 // "Freezing rain warning"
    std::wstring area;                 // "Timmins - Cochrane"
    std::wstring nameFr, areaFr;       // "Avertissement de pluie verglaçante" (from the same feed)
    std::string type;                  // warning / watch / advisory / statement
    std::string colour;                // red / orange / yellow / none
    double ends = 0;                   // epoch, 0 = unknown
    std::vector<std::vector<Geo::LL>> rings;
    std::vector<std::string> airports; // airport codes inside the alert area
    int Severity() const;              // 3 = red / warning ... 0 = statement
};

class AlertService {
public:
    ~AlertService() { Stop(); }
    void Start(const Config::Settings& s);
    void Stop();
    bool FetchOnce(const Config::Settings& s);
    void SetStatic(const std::vector<WeatherAlert>& a);
    std::vector<WeatherAlert> Snapshot() const;

private:
    void Run();
    Config::Settings cfg_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
    std::vector<WeatherAlert> data_;
};

// NOAA SWPC 3-day planetary K-index forecast (services.swpc.noaa.gov, free, no key).
struct KpBin {
    double t = 0;   // start of the 3-hour bin, UTC epoch
    double kp = 0;
    bool predicted = false;
};

// What the board says about the northern lights for one place.
struct AuroraOutlook {
    int level = 0;        // 0 nothing to say, 1 possible low in the north, 2 good chance, 3 likely overhead
    double kp = 0;        // strongest Kp in the dark hours
    double best = 0;      // start of the strongest 3-hour window
    bool now = false;     // it is dark and the current window already qualifies
    bool showBest = false;
};
// Thresholds suit ~59 deg geomagnetic latitude (Detour Lake, Timmins): Kp 3 shows low on the
// northern horizon, Kp 4 well up the sky, Kp 5+ overhead. Clouds can still hide it.
AuroraOutlook AuroraFor(const std::vector<KpBin>& bins, double now, Geo::LL where, double minKp);

class AuroraService {
public:
    ~AuroraService() { Stop(); }
    void Start();
    void Stop();
    bool FetchOnce();
    void SetStatic(const std::vector<KpBin>& b);
    std::vector<KpBin> Snapshot() const;

private:
    void Run();
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
    std::vector<KpBin> data_;
};

class RouteService {
public:
    ~RouteService() { Stop(); }
    void Start();
    void Stop();
    // Non-blocking: true when known; otherwise queues a lookup.
    bool Lookup(const std::string& callsign, std::wstring& airline, std::wstring& route);
    void ResolveNow(const std::string& callsign);  // blocking (screenshots)
    void Seed(const std::string& callsign, const std::wstring& airline, const std::wstring& route);

private:
    struct Entry {
        bool done = false, found = false;
        std::wstring airline, route;
    };
    void Run();
    void Fetch(const std::string& callsign);
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
    std::map<std::string, Entry> cache_;
    std::deque<std::string> queue_;
};

bool IsAirlineCallsign(const std::string& cs);  // e.g. ACA870, WJA2214
}
