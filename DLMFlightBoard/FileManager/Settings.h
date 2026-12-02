#pragma once

namespace Json
{
    class Value;
}

// Config\settings.json, read once at start-up.
namespace Config
{
    struct NewsFeed
    {
        std::wstring Source, Url;
    };

    struct CityWeather
    {
        std::wstring City; // what the board shows, e.g. BARRIE
        std::string Id;    // Environment Canada city page, e.g. on-151
    };

    struct Airport
    {
        std::string Code;  // e.g. CDT9
        std::wstring Name; // e.g. Detour Lake
        std::wstring City; // e.g. DETOUR LAKE (shown big on the board)
        double Lat = 0, Lon = 0, ElevFt = 0;
        double RunwayTrueDeg = -1; // draws a runway bar on the map when >= 0
        bool ShowOnMap = true;
        bool Route = true;     // dashed route line to the mine (only where flights really go)
        bool HasCoords = true; // false for airports only known by code (from flight data)
        Geo::LL Ll() const
        {
            return {Lat, Lon};
        }
    };

    // A stretch of highway for the roads panel: Ontario 511 sections on these highways with any
    // point inside the box count towards it.
    struct RoadRoute
    {
        std::wstring Name;                 // "Timmins – Sudbury"
        std::vector<std::string> Highways; // {"144"}
        double Box[4] = {0, 0, 0, 0};      // min lat, min lon, max lat, max lon
    };

    // FlightAware AeroAPI (optional, needs a key). Polls GET /airports/{home}/flights.
    struct AeroApiConfig
    {
        bool Enabled = false;
        std::wstring ApiKey;
        int MaxCallsPerDay = 8;      // 8 calls x $0.02 x 31 days = $4.96 (inside the free $5 credit)
        int ActiveStartMin = 5 * 60; // only call during these local hours
        int ActiveEndMin = 21 * 60;
    };

    // FlightAware's public pages (free, no key): the home airport page, then the page of each
    // flight that touches home.
    struct FlightAwareWebConfig
    {
        bool Enabled = true; // free, so on even when an older settings.json has no "flightaware" section
        double IntervalMin = 10;     // the airport page, and each flight while it is in the air
        double CloseIntervalMin = 2; // a flight's page while it is about to take off
        double CloseBeforeMin = 20;  // "about to take off" starts this long before its departure time
        double AdsbIdleSec = 0;      // ADS-B checks while nothing is about to leave or in the air (0 = off)
        double AdsbFastSec = 60;     // ADS-B checks around takeoff and landing
        double AdsbCruiseMin = 10;   // ADS-B checks while a flight is cruising; the board fills in between
        double AdsbTakeoffMin = 10;  // "takeoff" lasts this long after wheels-up
        double AdsbLandingMin = 15;  // "landing" starts this long before the ETA at the mine
        bool Trace = false;          // detailed log of every check, for testing
        int ActiveStartMin = 5 * 60;
        int ActiveEndMin = 21 * 60;
    };

    // Weather at the mine from Environment Canada: the nearest automatic station and the area's
    // public forecast.
    struct MineWeatherConfig
    {
        bool Enabled = true;
        std::string Station = "KES";    // swob station id (Kesagami, ~45 km from CDT9)
        std::string Forecast = "on-33"; // city page id (Cochrane)
        double IntervalMin = 15;
    };

    // The daytime quiet screen: nothing flying and no departure within night.wakeBeforeMin.
    struct QuietConfig
    {
        bool Enabled = true;
    };

    struct FeedConfig
    {
        std::wstring Name;
        std::wstring Url;
        double IntervalSec = 10;
        std::vector<std::pair<std::wstring, std::wstring>> Headers;
    };

    struct Settings
    {
        std::wstring Title = L"DETOUR LAKE";
        std::wstring Subtitle = L"AIR OPERATIONS  ·  CDT9";
        std::wstring SubtitleFr = L"OPÉRATIONS AÉRIENNES  ·  CDT9";
        std::string HomeCode = "CDT9";
        std::vector<Airport> Airports;
        std::vector<FeedConfig> Feeds;

        bool WeatherEnabled = true;
        std::vector<std::string> WeatherStations{"CYSB", "CYYB", "CYTS", "CYYZ"};
        std::vector<CityWeather> WeatherCityPages{{L"BARRIE", "on-151"}}; // towns with no airport report
        double WeatherIntervalMin = 10;
        MineWeatherConfig MineWeather;
        QuietConfig Quiet;

        // display
        int Monitor = 0;
        bool Fullscreen = true;
        bool HideCursor = true;
        bool KeepAwake = true;
        bool PixelShift = true;        // slow 1-3 px drift to protect OLED/plasma TVs
        int SyncInterval = 2;          // 2 = half refresh rate (30 fps on a 60 Hz TV), 1 = every vblank
        bool ShowOtherTraffic = false; // airliners overhead + grey aircraft on the map (off: only flights in/out of home)
        double OtherTrafficNm = 80;    // show non-scheduled aircraft this close to home
        double LandedHoldMin = 45;     // keep landed arrivals on the board this long
        double DepartedHoldMin = 30;   // keep departed flights on the board this long
        double OnTimeToleranceMin = 5;
        // Board language: "en", "fr", or "alternate" (switches every languageSeconds).
        std::string Language = "en";
        double LanguageSeconds = 60;
        // Night screen: a dim clock + next departure while nothing is flying and nothing leaves soon.
        bool NightEnabled = true;
        double NightWakeBeforeMin = 90;                  // full board this long before the next departure
        double NightAfterLastMin = 30;                   // ...and for this long after a flight lands or leaves
        int NightFromMin = 21 * 60, NightToMin = 5 * 60; // night screen only between these times
        // extras (all free)
        bool WeatherAlerts = true;  // Environment Canada alerts covering the mine / destinations
        bool OverheadRoutes = true; // look up airline + route for aircraft passing overhead (adsbdb)
        double OverheadNm = 150;    // "overhead now" list radius
        bool Aurora = true;         // NOAA northern-lights forecast for the night ahead
        // CP24-style ticker along the bottom: road + weather alerts and Canada headlines
        bool TickerEnabled = true;
        bool TickerNews = true;
        std::wstring NewsUrl[2] = {L"https://www.cbc.ca/webfeed/rss/rss-canada", L"https://ici.radio-canada.ca/rss/4159"};
        std::wstring NewsSource[2] = {L"CBC NEWS", L"RADIO-CANADA"};
        std::vector<NewsFeed> ExtraNewsFeeds[2]; // more RSS feeds from settings.json, none by default
        // Ontario 511 roads (needs the free developer key from 511on.ca)
        bool RoadsEnabled = true;
        std::string RoadsKey;
        bool RoadCameras = true;
        std::vector<RoadRoute> RoadRoutes;
        std::wstring RoadsTestDir; // --roads-file DIR: read saved 511 JSON instead of the API (testing)
        double AuroraMinKp = 3;    // say nothing below this Kp

        // ETA model
        // Fitted to 21 real CDT9 approaches (Nov 2026): ETA error +-0.5 min. See docs/flight-data-notes.md.
        double ApproachPadMin = 1.8;
        double DefaultCruiseKt = 255;
        double TaxiOutMin = 10; // CDT9 departures are wheels-up ~10 min after their filed time
        double TurnaroundMin = 20;
        double DepartureGraceMin = 20;
        double LostSignalLandedNm = 30; // ADS-B usually ends ~25 NM out at CDT9 (checked on PAG4330)

        // automatic detection
        bool AutoDetect = true; // list unscheduled arrivals near home
        double AutoDetectNm = 35;
        double AutoDetectMaxAltFt = 12000;
        bool AutoMatch = true;                            // pair scheduled flights without IDs to aircraft flying the route
        double AutoMatchWithinNm = 80;                    // ...but only once they're this close to the mine (busy airspace further out)
        std::vector<std::string> CallsignPrefixes{"PAG"}; // operators whose flights in/out of home are added automatically

        AeroApiConfig Aeroapi;
        FlightAwareWebConfig FlightawareWeb;

        // map framing (lat/lon box that must be visible)
        double MapMinLat = 46.05, MapMaxLat = 50.45, MapMinLon = -81.8, MapMaxLon = -79.2;
        double MapRangeRingsNm[3] = {50, 100, 0};
        std::vector<std::wstring> MapPlaces{L"Cochrane"}; // towns labelled on the map besides the airports

        const Airport* FindAirport(const std::string& code) const;
        const Airport* Home() const
        {
            return FindAirport(HomeCode);
        }
    };

    extern Settings g_Settings;

    bool LoadSettings(const std::wstring& path, Settings& s, std::wstring& err);
    void ApplyDefaultAirports(Settings& s);

    int ParseClock(const std::string& hhmm); // "07:45" -> 465, -1 if empty/invalid
    std::vector<std::string> StringList(const Json::Value& v);
}
