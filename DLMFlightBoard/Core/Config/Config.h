#pragma once
#include <string>
#include <utility>
#include <vector>

#include "Core/Common/Geo.h"

struct Airport {
    std::string code;          // e.g. CDT9
    std::wstring name;         // e.g. Detour Lake
    std::wstring city;         // e.g. DETOUR LAKE (shown big on the board)
    double lat = 0, lon = 0, elevFt = 0;
    double runwayTrueDeg = -1; // draws a runway bar on the map when >= 0
    bool showOnMap = true;
    bool route = true;         // dashed route line to the mine (only where flights really go)
    bool hasCoords = true;     // false for airports only known by code (from flight data)
    geo::LL ll() const { return {lat, lon}; }
};

// A stretch of highway for the roads panel: Ontario 511 sections on these highways with any
// point inside the box count towards it.
struct RoadRoute {
    std::wstring name;                  // "Timmins – Sudbury"
    std::vector<std::string> highways;  // {"144"}
    double box[4] = {0, 0, 0, 0};       // min lat, min lon, max lat, max lon
};

// FlightAware AeroAPI (optional, needs a key). Polls GET /airports/{home}/flights.
struct AeroApiConfig {
    bool enabled = false;
    std::wstring apiKey;
    int maxCallsPerDay = 8;       // 8 calls x $0.02 x 31 days = $4.96 (inside the free $5 credit)
    int activeStartMin = 5 * 60;  // only call during these local hours
    int activeEndMin = 21 * 60;
};

struct FeedConfig {
    std::wstring name;
    std::wstring url;
    double intervalSec = 10;
    std::vector<std::pair<std::wstring, std::wstring>> headers;
};

struct Settings {
    std::wstring title = L"DETOUR LAKE";
    std::wstring subtitle = L"AIR OPERATIONS  ·  CDT9";
    std::wstring subtitleFr = L"OPÉRATIONS AÉRIENNES  ·  CDT9";
    std::string home = "CDT9";
    std::vector<Airport> airports;
    std::vector<FeedConfig> feeds;

    bool weatherEnabled = true;
    std::vector<std::string> weatherStations{"CYSB", "CYYB", "CYTS", "CYYZ"};
    double weatherIntervalMin = 10;

    // display
    int monitor = 0;
    bool fullscreen = true;
    bool hideCursor = true;
    bool keepAwake = true;
    bool pixelShift = true;       // slow 1-3 px drift to protect OLED/plasma TVs
    int syncInterval = 2;         // 2 = half refresh rate (30 fps on a 60 Hz TV), 1 = every vblank
    bool showOtherTraffic = false;// airliners overhead + grey aircraft on the map (off: only flights in/out of home)
    double otherTrafficNm = 80;   // show non-scheduled aircraft this close to home
    double landedHoldMin = 45;    // keep landed arrivals on the board this long
    double departedHoldMin = 30;  // keep departed flights on the board this long
    double onTimeToleranceMin = 5;
    // Board language: "en", "fr", or "alternate" (switches every languageSeconds).
    std::string language = "alternate";
    double languageSeconds = 20;
    // Night screen: a dim clock + next departure while nothing is flying and nothing leaves soon.
    bool nightEnabled = true;
    double nightWakeBeforeMin = 90;    // full board this long before the next departure
    double nightAfterLastMin = 30;     // ...and for this long after a flight lands or leaves
    int nightFromMin = 21 * 60, nightToMin = 5 * 60;  // night screen only between these times
    // extras (all free)
    bool weatherAlerts = true;    // Environment Canada alerts covering the mine / destinations
    bool overheadRoutes = true;   // look up airline + route for aircraft passing overhead (adsbdb)
    double overheadNm = 150;      // "overhead now" list radius
    bool aurora = true;           // NOAA northern-lights forecast for the night ahead
    // CP24-style ticker along the bottom: road + weather alerts and Canada headlines
    bool tickerEnabled = true;
    bool tickerNews = true;
    std::wstring newsUrl[2] = {L"https://www.cbc.ca/webfeed/rss/rss-canada", L"https://ici.radio-canada.ca/rss/4159"};
    std::wstring newsSource[2] = {L"CBC NEWS", L"RADIO-CANADA"};
    // Ontario 511 roads (needs the free developer key from 511on.ca)
    bool roadsEnabled = true;
    std::string roadsKey;
    bool roadCameras = true;
    std::vector<RoadRoute> roadRoutes;
    std::wstring roadsTestDir;    // --roads-file DIR: read saved 511 JSON instead of the API (testing)
    double auroraMinKp = 3;       // say nothing below this Kp

    // ETA model
    // Fitted to 21 real CDT9 approaches (Nov 2026): ETA error +-0.5 min. See docs/flight-data-notes.md.
    double approachPadMin = 1.8;
    double defaultCruiseKt = 255;
    double taxiOutMin = 10;       // CDT9 departures are wheels-up ~10 min after their filed time
    double turnaroundMin = 20;
    double departureGraceMin = 20;
    double lostSignalLandedNm = 30;   // ADS-B usually ends ~25 NM out at CDT9 (checked on PAG4330)

    // automatic detection
    bool autoDetect = true;       // list unscheduled arrivals near home
    double autoDetectNm = 35;
    double autoDetectMaxAltFt = 12000;
    bool autoMatch = true;        // pair scheduled flights without IDs to aircraft flying the route
    double autoMatchWithinNm = 80;// ...but only once they're this close to the mine (busy airspace further out)
    std::vector<std::string> callsignPrefixes{"PAG"};  // operators whose flights in/out of home are added automatically

    AeroApiConfig aeroapi;

    // map framing (lat/lon box that must be visible)
    double mapMinLat = 46.05, mapMaxLat = 50.45, mapMinLon = -81.8, mapMaxLon = -79.2;
    double mapRangeRingsNm[3] = {50, 100, 0};
    std::vector<std::wstring> mapPlaces{L"Cochrane"};  // towns labelled on the map besides the airports

    const Airport* FindAirport(const std::string& code) const;
    const Airport* Home() const { return FindAirport(home); }
};

bool LoadSettings(const std::wstring& path, Settings& s, std::wstring& err);
void ApplyDefaultAirports(Settings& s);

struct ScheduledFlight {
    std::string flight;              // display id, e.g. "DLM 201"
    std::string from, to;            // airport codes
    int depMin = -1, arrMin = -1;    // local minutes after midnight (arr may exceed 1440)
    std::vector<int> days;           // 0=Sun..6=Sat, empty = every day
    std::string date;                // YYYY-MM-DD for one-off flights
    std::string callsign, registration, hex;
    std::wstring aircraft, op, remark;
    std::wstring route;              // shown under the city, e.g. "Toronto → North Bay"
    std::string status;              // manual override: CANCELLED, DELAYED, ON TIME
    int estDepMin = -1, estArrMin = -1;
    std::string inbound;             // flight id this departure waits for
};

struct Schedule {
    std::wstring notice;
    std::vector<ScheduledFlight> flights;
};

bool ParseSchedule(const std::string& text, Schedule& s, std::wstring& err);
bool LoadSchedule(const std::wstring& path, Schedule& s, std::wstring& err);
bool ReadFileUtf8(const std::wstring& path, std::string& out);
int ParseClock(const std::string& hhmm);  // "07:45" -> 465, -1 if empty/invalid
