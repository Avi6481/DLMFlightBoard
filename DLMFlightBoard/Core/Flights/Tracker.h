#pragma once
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

#include "Core/Flights/AeroApi.h"
#include "Core/Common/Common.h"
#include "Core/Config/Config.h"
#include "Core/Flights/Traffic.h"

namespace Core::Flights
{

enum class Phase { Scheduled, Airborne, Approach, Landed, Cancelled };

// Colour intent for text/pills; the renderer maps these to theme tokens.
enum class Tone { Neutral, Good, Early, Warn, Bad, Info, Muted, Accent };

struct FlightState {
    std::string key;  // "<flight>|yyyymmdd", "fa|<id>" or "auto|<callsign>|yyyymmdd|in/out"
    Config::ScheduledFlight def;
    LocalDate date;
    const Config::Airport* from = nullptr;
    const Config::Airport* to = nullptr;
    double schedDep = 0, schedArr = 0;
    bool isAuto = false;       // picked up from ADS-B, not on the schedule
    bool hasProv = false;      // FlightAware data attached
    ProviderFlight prov;

    Phase phase = Phase::Scheduled;
    std::string hex;           // matched aircraft
    bool autoMatched = false;  // matched by route/time rather than by ID
    double actualDep = 0, actualArr = 0;
    bool arrivalEstimated = false;   // landing inferred after losing the signal
    bool arrivalTimeUnknown = false; // found already parked at the destination
    bool noUpdate = false;           // trackable but never seen, long after departure time

    double eta = 0;  // smoothed live ETA, 0 = none yet
    double lastEtaUpdate = 0;
    double estDep = 0, estArr = 0;

    bool hasFix = false;
    Geo::LL lastPos;
    double lastPosTime = 0, lastAlt = 0, lastGs = 0, lastTrack = 0;
    bool signalLost = false;
    double progress = -1;

    int announcedDelay = 0;          // last delay a notification went out for

    bool HasIds() const { return !def.callsign.empty() || !def.registration.empty() || !def.hex.empty(); }
    double BlockSec() const { return schedArr - schedDep; }
    bool Geo() const { return from && to && from->hasCoords && to->hasCoords; }
};

struct BoardRow {
    std::string key;  // stable identity, used by the renderer to animate the row
    std::wstring flight, sub, place, placeSub, sched, est, delta, status;
    Tone statusTone = Tone::Neutral, estTone = Tone::Neutral, deltaTone = Tone::Muted;
    Tone placeSubTone = Tone::Muted;  // the line under the city (e.g. where the aircraft is)
    double progress = -1;  // 0..1 when airborne
    bool live = false;     // currently seen on ADS-B
    bool unscheduled = false;
    bool pulse = false;    // gently breathes (arriving)
    bool done = false;     // landed, departed or cancelled - not the "next" flight
    double sortKey = 0;
};

struct MapPlane {
    std::string hex;          // live aircraft (renderer smooths its motion); empty for estimated positions
    std::string key;          // stable identity for fades
    Geo::LL pos;
    double track = 0;
    bool estimated = false;   // dead-reckoned position (signal lost or not tracked)
    bool tracked = false;     // one of our flights (scheduled or auto-detected)
    bool onGround = false;
    std::wstring label, line2, line3;
    Tone tone = Tone::Neutral;
    bool hasDest = false;
    Geo::LL dest;
};

// The next departure, with everything someone in the lounge wants to know about it.
struct NextFlight {
    bool valid = false;
    bool laterDay = false;           // nothing left today: this is the next operating day
    std::string key;
    std::wstring flight, aircraft, destCity, dayLabel;
    std::string destCode;
    double schedDep = 0, estDep = 0, estArr = 0;
    std::wstring status;
    Tone statusTone = Tone::Neutral, timeTone = Tone::Neutral;
    bool pulse = false;
    std::wstring countdown;          // "IN 23 MIN", "20 MIN LATE  ·  IN 43 MIN"
    Tone countdownTone = Tone::Muted;
    // the aircraft coming to pick them up
    int aircraftPhase = 0;           // 0 unknown, 1 not left yet, 2 on its way, 3 here, 4 cancelled
    std::wstring aircraftText;
    std::wstring aircraftFrom;       // origin city, for the progress bar
    double aircraftProgress = -1;
    std::string aircraftKey;
};

// A flight on its way to the mine, for the main card. All of it comes from live tracking.
struct InboundInfo {
    std::string key;
    std::wstring flight, aircraft, fromCity;
    std::string fromCode;
    double eta = 0;          // touchdown (estimated while flying, then the arrival time)
    double left = 0;         // when it left (or was first seen leaving)
    double lastSeen = 0;     // last ADS-B position
    double distNm = -1, altFt = 0, gsKt = 0;
    double progress = -1;
    bool estimated = false;  // below radar coverage: worked out from its last position
    int stage = 0;           // 0 en route, 1 on approach, 2 below radar coverage, 3 arrived
};

// Something that arrived at or left the mine today.
struct TodayItem {
    bool arrival = true;
    std::wstring flight, place;   // place: where it came from / went
    double time = 0;
    bool estimated = false;       // arrival called at the estimate, or departure first seen in flight
};

// One flight's path today, for the faint "today's flights" layer on the map.
struct DayTrack {
    std::string key;
    std::vector<Geo::LL> pts;               // where ADS-B saw it, oldest first
    bool hasStart = false, hasEnd = false;  // stretches below radar coverage, to / from the airport
    Geo::LL start, end;
};

// What the tracker remembers of a flight's path (also written to logs\tracks-<date>.csv).
struct TrackLog {
    std::string from, to;
    std::vector<Geo::LL> pts;
};

// Aircraft passing overhead (shown when the board is quiet).
struct OverheadItem {
    std::string hex, callsign;
    std::wstring type, dir, airline, route;
    double altFt = 0, distNm = 0;
};

// Picks the notification's icon.
enum class EventKind { Info, PickedUp, Departed, Approach, Landed, Cancelled, Delayed, OnTime, Weather };

struct FlightEvent {
    std::wstring text, textFr;  // the same notification in English and French
    Tone tone = Tone::Info;
    EventKind kind = EventKind::Info;
};

struct ViewModel {
    std::vector<BoardRow> arrivals, departures;
    std::vector<MapPlane> planes;
    std::wstring notice;
    std::wstring scheduleError;
    std::wstring nextArrival, nextDeparture;  // shown when a section is empty
    NextFlight next;
    std::vector<OverheadItem> overhead;
    struct Upcoming {
        std::wstring day, flight, dest;
        double dep = 0;
    };
    std::vector<Upcoming> upcoming;  // next departures on the coming days
    std::vector<DayTrack> tracks;    // every flight in or out of home today
    bool night = false;              // quiet: nothing flying, nothing leaving soon
    std::vector<InboundInfo> inbound;  // on its way to the mine now (or just arrived)
    std::vector<TodayItem> today;      // arrivals and departures seen today, newest first
    bool hasSchedule = false;          // schedule.json lists flights (optional)
};

// A flight already finished earlier today (read back from the delay log after a restart).
struct RestoredFlight {
    double actualDep = 0, actualArr = 0;
    bool cancelled = false, estimated = false;
};

class Tracker {
public:
    void Configure(const Config::Settings* s) { settings_ = s; }
    void Restore(std::map<std::string, RestoredFlight> done) { restored_ = std::move(done); }
    // Called once when a flight lands (or is cancelled) - used for the delay log.
    void OnCompleted(std::function<void(const FlightState&)> fn) { onCompleted_ = std::move(fn); }
    // Today's flown paths: read back after a restart, and each new point handed out to be saved.
    void RestoreTracks(int dayKey, std::map<std::string, TrackLog> logs) {
        trackDay_ = dayKey;
        dayTracks_ = std::move(logs);
    }
    using TrackPointFn = std::function<void(const std::string& key, const TrackLog& log, Geo::LL p)>;
    void OnTrackPoint(TrackPointFn fn) { onTrackPoint_ = std::move(fn); }
    void SetSchedule(const Config::Schedule& sched);
    const Config::Schedule& GetSchedule() const { return sched_; }
    void SetProviderFlights(std::vector<ProviderFlight> flights);
    void Update(double now, const std::vector<Aircraft>& traffic, bool feedHealthy);
    void Build(double now, const std::vector<Aircraft>& traffic, ViewModel& vm) const;
    std::vector<FlightEvent> TakeEvents();

private:
    void Instantiate(double now);
    bool Consistent(const FlightState& s, const Aircraft& a, double now, bool idMatch, double& score) const;
    void ApplyFix(FlightState& s, const Aircraft& a, double now);
    void RecordTrack(const FlightState& s, Geo::LL p, bool ground, double now);
    void BuildTracks(double now, ViewModel& vm) const;
    void NoFix(FlightState& s, double now);
    double RemainingSec(double distNm, double gsKt) const;
    void Estimate(FlightState& s, double now, bool feedHealthy);
    void AutoPickup(double now, const std::vector<const Aircraft*>& live, std::unordered_set<std::string>& usedHex);
    void Announce(FlightState& s, Phase was, double now);
    const FlightState* InboundOf(const FlightState& s) const;
    const FlightState* OutboundOf(const FlightState& s) const;  // the departure this arrival's aircraft flies next
    const Config::Airport* AirportFor(const std::string& code, const std::wstring& city);
    BoardRow MakeRow(const FlightState& s, double now, bool departure) const;
    void BuildNext(double now, NextFlight& n) const;
    Tone PunctualityTone(double delayMin) const;
    std::wstring DeltaText(double delayMin) const;
    void Emit(const std::function<std::wstring()>& make, Tone tone, EventKind kind);  // built once per language

    const Config::Settings* settings_ = nullptr;
    Config::Schedule sched_;
    std::vector<ProviderFlight> prov_;
    std::map<std::string, FlightState> states_;
    std::deque<Config::Airport> extraAirports_;  // airports only known from flight data (stable addresses)
    int instantiatedDay_ = 0;
    bool dirty_ = true;
    bool feedHealthy_ = false;
    bool eventsArmed_ = false;
    std::vector<FlightEvent> events_;
    std::function<void(const FlightState&)> onCompleted_;
    std::map<std::string, RestoredFlight> restored_;
    std::map<std::string, TrackLog> dayTracks_;
    int trackDay_ = 0;
    TrackPointFn onTrackPoint_;
};

std::wstring FormatAltitude(double ft);
std::wstring FormatIdent(const std::string& ident);  // "PAG4330" -> "PAG 4330"
std::wstring AircraftName(const std::string& icaoType);
std::wstring TitleCase(const std::wstring& s);
}
