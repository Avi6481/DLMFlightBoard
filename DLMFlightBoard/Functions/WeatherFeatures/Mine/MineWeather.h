#pragma once

// Weather at the mine from Environment Canada (free, Open Government Licence). CDT9 has no
// weather report of its own, so "now" comes from the nearest automatic station (Kesagami, about
// 45 km away) and the outlook from the public forecast for the area (Cochrane).
namespace Features::Weather::Mine
{
    // The station's latest hourly reading.
    struct Observation
    {
        std::wstring Station; // e.g. Kesagami
        double DistKm = -1;   // from the mine
        double Time = 0;      // epoch, 0 = nothing yet
        double TempC = -999;
        double WindKmh = -1, GustKmh = -1;
        int WindDir = -1; // where it blows from, degrees
        int Humidity = -1;
    };

    // One period of the forecast: "Tonight · Chance of flurries · Low −13".
    struct Period
    {
        std::wstring NameEn, NameFr;       // Today, Tonight, Tuesday... / Aujourd'hui, Ce soir et cette nuit...
        std::wstring SummaryEn, SummaryFr; // short: "Chance of flurries"
        int Icon = -1;                     // Environment Canada icon code
        double TempC = -999;
        bool High = true;      // a high (day) or a low (night)
        double WindChill = -999; // calculated wind chill for the period, when Environment Canada gives one
    };

    // One hour of the hourly forecast.
    struct Hour
    {
        double Time = 0; // epoch
        double TempC = -999;
        int Icon = -1; // Environment Canada icon code
        int Pop = -1;  // chance of precipitation, %
    };

    struct Forecast
    {
        std::wstring Place; // e.g. Cochrane
        std::vector<Period> Periods;
        std::vector<Hour> Hours; // the next 24 hours
        double Sunrise = 0, Sunset = 0;
        double Updated = 0;
    };

    extern Observation Now; // what the views read
    extern Forecast Outlook;

    void Start();
    void Stop();
    void FetchOnce(); // --screenshot
    void CheckNow(); // ask the source again now (debug panel)
    void Refresh();
    void Tick(double now);

    // Parsing (MineWeatherJson.cpp).
    bool ParseObservation(const std::string& body, Observation& out, std::string* err);
    bool ParseForecast(const std::string& body, Forecast& out, std::string* err);

    // The words the board shows (MineWeatherText.cpp).
    bool HasNow(double now);                    // a reading no older than three hours
    std::wstring Degrees(double c);             // "−5°", "—" when unknown
    double FeelsLike(const Observation& obs);   // wind chill, or the temperature when there is none
    std::wstring Wind(const Observation& obs);  // "NW 15–38 km/h", "calm"
    std::wstring Name(const Period& period);    // in the language on screen
    std::wstring Summary(const Period& period);
}
