#pragma once

namespace Features::Weather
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
        int WindKmh = -1, GustKmh = -1; // set instead of knots by a town's city page
        int IconCode = -1;              // Environment Canada icon, set by a town's city page
        std::string FltCat; // VFR / MVFR / IFR / LIFR
        double ObsTime = 0;
    };

    // Plain-language condition from a METAR weather string + cloud cover.
    std::wstring DescribeWeather(const std::string& wx, const std::string& cover, bool french = false);
}

namespace Config
{
    struct CityWeather;
}

// Airport weather reports from aviationweather.gov (free, no key), plus towns with no airport
// report from Environment Canada's city pages.
namespace Features::Weather::Metars
{
    extern std::vector<Metar> Stations; // what the views read, in settings.json order

    bool FetchCityPage(const Config::CityWeather& city, Metar& out);

    void Start();
    void Stop();
    bool FetchOnce();
    void CheckNow(); // ask the source again now (debug panel)
    void Refresh();
    void Tick(double now);

    // The words the board shows for one report.
    bool IsDay(const Metar& metar, double now);
    std::wstring Temperature(const Metar& metar); // "−3°", "—" when unknown
    std::wstring Wind(const Metar& metar);        // "22–37 km/h", "calm", empty when unknown
    std::wstring Condition(const Metar& metar);   // "Light Snow" / "Neige faible"
}
