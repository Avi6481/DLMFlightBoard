#pragma once
// Shared by the Tracker*.cpp files only.
#include "Tracker.h"
#include "FlightText.h"

namespace Features::Flights::Tracker
{
    extern Config::Schedule g_Sched;
    extern std::vector<ProviderFlight> g_Prov;
    extern std::map<std::string, FlightState> g_States;
    extern std::deque<Config::Airport> g_ExtraAirports; // airports only known from flight data (stable addresses)
    extern int g_InstantiatedDay;
    extern bool g_Dirty;
    extern bool g_FeedHealthy;
    extern bool g_EventsArmed;
    extern std::vector<FlightEvent> g_Events;
    extern std::function<void(const FlightState&)> g_OnCompleted;
    extern std::map<std::string, RestoredFlight> g_Restored;
    extern std::map<std::string, TrackLog> g_DayTracks;
    extern int g_TrackDay;
    extern TrackPointFn g_OnTrackPoint;

    // Tracker.cpp
    std::string DateString(const LocalDate& d);
    std::string DateKey(const LocalDate& d);
    LocalDate AddDays(const LocalDate& d, int days);
    bool OnGroundNear(const Aircraft& a, const Config::Airport* ap);
    std::wstring City(const Config::Airport* a);

    // TrackerSchedule.cpp
    const Config::Airport* AirportFor(const std::string& code, const std::wstring& city);
    void Instantiate(double now);

    // TrackerMatching.cpp
    bool Consistent(const FlightState& s, const Aircraft& a, double now, bool idMatch, double& score);
    void ApplyFix(FlightState& s, const Aircraft& a, double now);
    void NoFix(FlightState& s, double now);

    // TrackerEstimate.cpp
    double RemainingSec(double distNm, double gsKt);
    const FlightState* InboundOf(const FlightState& s);
    const FlightState* OutboundOf(const FlightState& s); // the departure this arrival's aircraft flies next
    void Estimate(FlightState& s, double now, bool feedHealthy);

    // TrackerAutoPickup.cpp
    const Config::Airport* LandingElsewhere(const Config::Settings& st, const Aircraft& a);
    void AutoPickup(double now, const std::vector<const Aircraft*>& live, std::unordered_set<std::string>& usedHex);

    // TrackerEvents.cpp
    void Emit(const std::function<std::wstring()>& make, Tone tone, EventKind kind); // built once per language
    void Announce(FlightState& s, Phase was, double now);

    // TrackerTrace.cpp
    void Trace(double now);

    // TrackerPace.cpp
    // An aircraft is lost only when a newer ADS-B check came back without it, not just because
    // its fix is old: between cruise checks an old fix is normal.
    bool Lost(double posTime, double now, bool flightAware);

    // TrackerTracks.cpp
    void RecordTrack(const FlightState& s, Geo::LL p, bool ground, double now);
    void BuildTracks(double now, ViewModel& vm);
    void BuildTrips(double now, ViewModel& vm);

    // TrackerRows.cpp
    Tone PunctualityTone(double delayMin);
    std::wstring DeltaText(double delayMin);
    BoardRow MakeRow(const FlightState& s, double now, bool departure);

    // TrackerNext.cpp
    void BuildNext(double now, NextFlight& n);
}
