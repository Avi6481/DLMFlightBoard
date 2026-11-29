#pragma once
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Core/Config/Config.h"

namespace Core::Weather
{

struct Metar {
    std::string station;
    std::wstring place;       // e.g. TIMMINS
    double tempC = -999;      // -999 = unknown
    std::wstring condition;   // e.g. LIGHT SNOW
    std::wstring conditionFr; // e.g. NEIGE FAIBLE
    std::string wx, cover;    // METAR weather string and lowest cloud cover, for the icon
    double visSm = -1;
    int windDir = -1, windKt = -1, gustKt = -1;
    std::string fltCat;       // VFR / MVFR / IFR / LIFR
    double obsTime = 0;
};

// Plain-language condition from a METAR weather string + cloud cover.
std::wstring DescribeWeather(const std::string& wx, const std::string& cover, bool french = false);

class WeatherService {
public:
    ~WeatherService() { Stop(); }
    void Start(const Config::Settings& s);
    void Stop();
    void SetStatic(const std::vector<Metar>& m);
    std::vector<Metar> Snapshot() const;
    bool FetchOnce(const Config::Settings& s);  // synchronous fetch (used by --screenshot)

private:
    void Run();
    std::vector<std::string> stations_;
    std::vector<Config::Airport> airports_;
    double intervalSec_ = 600;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
    std::vector<Metar> data_;
};
}
