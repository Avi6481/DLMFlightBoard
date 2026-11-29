#pragma once
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "Core/Config/Config.h"

namespace Core::Weather
{
    struct Metar
    {
        std::string Station;
        std::wstring Place;       // e.g. TIMMINS
        double TempC = -999;      // -999 = unknown
        std::wstring Condition;   // e.g. LIGHT SNOW
        std::wstring ConditionFr; // e.g. NEIGE FAIBLE
        std::string Wx, Cover;    // METAR weather string and lowest cloud cover, for the icon
        double VisSm = -1;
        int WindDir = -1, WindKt = -1, GustKt = -1;
        std::string FltCat; // VFR / MVFR / IFR / LIFR
        double ObsTime = 0;
    };

    // Plain-language condition from a METAR weather string + cloud cover.
    std::wstring DescribeWeather(const std::string& wx, const std::string& cover, bool french = false);

    class WeatherService
    {
    public:
        ~WeatherService()
        {
            Stop();
        }
        void Start(const Config::Settings& s);
        void Stop();
        void SetStatic(const std::vector<Metar>& m);
        std::vector<Metar> Snapshot() const;
        bool FetchOnce(const Config::Settings& s); // synchronous fetch (used by --screenshot)

    private:
        void Run();
        std::vector<std::string> m_Stations;
        std::vector<Config::Airport> m_Airports;
        double m_IntervalSec = 600;
        mutable std::mutex m_Mutex;
        std::condition_variable m_Cv;
        bool m_Stop = false;
        std::thread m_Thread;
        std::vector<Metar> m_Data;
    };
}
