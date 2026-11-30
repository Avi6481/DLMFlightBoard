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
        std::string FltCat; // VFR / MVFR / IFR / LIFR
        double ObsTime = 0;
    };

    // Plain-language condition from a METAR weather string + cloud cover.
    std::wstring DescribeWeather(const std::string& wx, const std::string& cover, bool french = false);
}

// Airport weather reports from aviationweather.gov (free, no key).
namespace Features::Weather::Metars
{
    extern std::vector<Metar> Stations; // what the views read, in settings.json order

    void Start();
    void Stop();
    bool FetchOnce();
    void Refresh();
    void Tick(double now);

    // The words the board shows for one report.
    bool IsDay(const Metar& metar, double now);
    std::wstring Temperature(const Metar& metar); // "−3°", "—" when unknown
    std::wstring Wind(const Metar& metar);        // "22–37 km/h", "calm", empty when unknown
    std::wstring Condition(const Metar& metar);   // "Light Snow" / "Neige faible"
}
