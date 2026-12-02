#pragma once
#include "Functions/Globals/Tone.h"

namespace Features::Weather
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
}

// Environment Canada weather alerts (api.weather.gc.ca, collection "weather-alerts").
namespace Features::Weather::Alerts
{
    extern std::vector<WeatherAlert> Active; // what the views read

    void Start();
    void Stop();
    bool FetchOnce();
    void CheckNow(); // ask the source again now (debug panel)
    void Refresh();
    void Tick(double now); // also sends a notification when a new alert covers the mine or a destination

    std::vector<WeatherAlert> Relevant(); // the ones covering the mine or a destination
    Tone ToneOf(const WeatherAlert& alert);
    std::wstring NameOf(const WeatherAlert& alert); // in the board's language
    std::wstring AreaOf(const WeatherAlert& alert);
}
