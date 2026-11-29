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
    enum class Phase
    {
        Scheduled,
        Airborne,
        Approach,
        Landed,
        Cancelled
    };

    // Colour intent for text/pills; the renderer maps these to theme tokens.
    enum class Tone
    {
        Neutral,
        Good,
        Early,
        Warn,
        Bad,
        Info,
        Muted,
        Accent
    };

    struct FlightState
    {
        std::string Key; // "<flight>|yyyymmdd", "fa|<id>" or "auto|<callsign>|yyyymmdd|in/out"
        Config::ScheduledFlight Def;
        LocalDate Date;
        const Config::Airport* From = nullptr;
        const Config::Airport* To = nullptr;
        double SchedDep = 0, SchedArr = 0;
        bool IsAuto = false;  // picked up from ADS-B, not on the schedule
        bool HasProv = false; // FlightAware data attached
        ProviderFlight Prov;

        Phase Phase = Phase::Scheduled;
        std::string Hex;          // matched aircraft
        bool AutoMatched = false; // matched by route/time rather than by ID
        double ActualDep = 0, ActualArr = 0;
        bool ArrivalEstimated = false;   // landing inferred after losing the signal
        bool ArrivalTimeUnknown = false; // found already parked at the destination
        bool NoUpdate = false;           // trackable but never seen, long after departure time

        double Eta = 0; // smoothed live ETA, 0 = none yet
        double LastEtaUpdate = 0;
        double EstDep = 0, EstArr = 0;

        bool HasFix = false;
        Geo::LL LastPos;
        double LastPosTime = 0, LastAlt = 0, LastGs = 0, LastTrack = 0;
        bool SignalLost = false;
        double Progress = -1;

        int AnnouncedDelay = 0; // last delay a notification went out for

        bool HasIds() const
        {
            return !Def.Callsign.empty() || !Def.Registration.empty() || !Def.Hex.empty();
        }
        double BlockSec() const
        {
            return SchedArr - SchedDep;
        }
        bool Geo() const
        {
            return From && To && From->HasCoords && To->HasCoords;
        }
    };

    struct BoardRow
    {
        std::string Key; // stable identity, used by the renderer to animate the row
        std::wstring Flight, Sub, Place, PlaceSub, Sched, Est, Delta, Status;
        Tone StatusTone = Tone::Neutral, EstTone = Tone::Neutral, DeltaTone = Tone::Muted;
        Tone PlaceSubTone = Tone::Muted; // the line under the city (e.g. where the aircraft is)
        double Progress = -1;            // 0..1 when airborne
        bool Live = false;               // currently seen on ADS-B
        bool Unscheduled = false;
        bool Pulse = false; // gently breathes (arriving)
        bool Done = false;  // landed, departed or cancelled - not the "next" flight
        double SortKey = 0;
    };

    struct MapPlane
    {
        std::string Hex; // live aircraft (renderer smooths its motion); empty for estimated positions
        std::string Key; // stable identity for fades
        Geo::LL Pos;
        double Track = 0;
        bool Estimated = false; // dead-reckoned position (signal lost or not tracked)
        bool Tracked = false;   // one of our flights (scheduled or auto-detected)
        bool OnGround = false;
        std::wstring Label, Line2, Line3;
        Tone Tone = Tone::Neutral;
        bool HasDest = false;
        Geo::LL Dest;
    };

    // The next departure, with everything someone in the lounge wants to know about it.
    struct NextFlight
    {
        bool Valid = false;
        bool LaterDay = false; // nothing left today: this is the next operating day
        std::string Key;
        std::wstring Flight, Aircraft, DestCity, DayLabel;
        std::string DestCode;
        double SchedDep = 0, EstDep = 0, EstArr = 0;
        std::wstring Status;
        Tone StatusTone = Tone::Neutral, TimeTone = Tone::Neutral;
        bool Pulse = false;
        std::wstring Countdown; // "IN 23 MIN", "20 MIN LATE  ·  IN 43 MIN"
        Tone CountdownTone = Tone::Muted;
        // the aircraft coming to pick them up
        int AircraftPhase = 0; // 0 unknown, 1 not left yet, 2 on its way, 3 here, 4 cancelled
        std::wstring AircraftText;
        std::wstring AircraftFrom; // origin city, for the progress bar
        double AircraftProgress = -1;
        std::string AircraftKey;
    };

    // A flight on its way to the mine, for the main card. All of it comes from live tracking.
    struct InboundInfo
    {
        std::string Key;
        std::wstring Flight, Aircraft, FromCity;
        std::string FromCode;
        double Eta = 0;      // touchdown (estimated while flying, then the arrival time)
        double Left = 0;     // when it left (or was first seen leaving)
        double LastSeen = 0; // last ADS-B position
        double DistNm = -1, AltFt = 0, GsKt = 0;
        double Progress = -1;
        bool Estimated = false; // below radar coverage: worked out from its last position
        int Stage = 0;          // 0 en route, 1 on approach, 2 below radar coverage, 3 arrived
    };

    // Something that arrived at or left the mine today.
    struct TodayItem
    {
        bool Arrival = true;
        std::wstring Flight, Place; // place: where it came from / went
        double Time = 0;
        bool Estimated = false; // arrival called at the estimate, or departure first seen in flight
    };

    // One flight's path today, for the faint "today's flights" layer on the map.
    struct DayTrack
    {
        std::string Key;
        std::vector<Geo::LL> Pts;              // where ADS-B saw it, oldest first
        bool HasStart = false, HasEnd = false; // stretches below radar coverage, to / from the airport
        Geo::LL Start, End;
    };

    // What the tracker remembers of a flight's path (also written to logs\tracks-<date>.csv).
    struct TrackLog
    {
        std::string From, To;
        std::vector<Geo::LL> Pts;
    };

    // Aircraft passing overhead (shown when the board is quiet).
    struct OverheadItem
    {
        std::string Hex, Callsign;
        std::wstring Type, Dir, Airline, Route;
        double AltFt = 0, DistNm = 0;
    };

    // Picks the notification's icon.
    enum class EventKind
    {
        Info,
        PickedUp,
        Departed,
        Approach,
        Landed,
        Cancelled,
        Delayed,
        OnTime,
        Weather
    };

    struct FlightEvent
    {
        std::wstring Text, TextFr; // the same notification in English and French
        Tone Tone = Tone::Info;
        EventKind Kind = EventKind::Info;
    };

    struct ViewModel
    {
        std::vector<BoardRow> Arrivals, Departures;
        std::vector<MapPlane> Planes;
        std::wstring Notice;
        std::wstring ScheduleError;
        std::wstring NextArrival, NextDeparture; // shown when a section is empty
        NextFlight Next;
        std::vector<OverheadItem> Overhead;
        struct Upcoming
        {
            std::wstring Day, Flight, Dest;
            double Dep = 0;
        };
        std::vector<Upcoming> Upcoming;   // next departures on the coming days
        std::vector<DayTrack> Tracks;     // every flight in or out of home today
        bool Night = false;               // quiet: nothing flying, nothing leaving soon
        std::vector<InboundInfo> Inbound; // on its way to the mine now (or just arrived)
        std::vector<TodayItem> Today;     // arrivals and departures seen today, newest first
        bool HasSchedule = false;         // schedule.json lists flights (optional)
    };

    // A flight already finished earlier today (read back from the delay log after a restart).
    struct RestoredFlight
    {
        double ActualDep = 0, ActualArr = 0;
        bool Cancelled = false, Estimated = false;
    };

    class Tracker
    {
    public:
        void Configure(const Config::Settings* s)
        {
            m_Settings = s;
        }
        void Restore(std::map<std::string, RestoredFlight> done)
        {
            m_Restored = std::move(done);
        }
        // Called once when a flight lands (or is cancelled) - used for the delay log.
        void OnCompleted(std::function<void(const FlightState&)> fn)
        {
            m_OnCompleted = std::move(fn);
        }
        // Today's flown paths: read back after a restart, and each new point handed out to be saved.
        void RestoreTracks(int dayKey, std::map<std::string, TrackLog> logs)
        {
            m_TrackDay = dayKey;
            m_DayTracks = std::move(logs);
        }
        using TrackPointFn = std::function<void(const std::string& key, const TrackLog& log, Geo::LL p)>;
        void OnTrackPoint(TrackPointFn fn)
        {
            m_OnTrackPoint = std::move(fn);
        }
        void SetSchedule(const Config::Schedule& sched);
        const Config::Schedule& GetSchedule() const
        {
            return m_Sched;
        }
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
        const FlightState* OutboundOf(const FlightState& s) const; // the departure this arrival's aircraft flies next
        const Config::Airport* AirportFor(const std::string& code, const std::wstring& city);
        BoardRow MakeRow(const FlightState& s, double now, bool departure) const;
        void BuildNext(double now, NextFlight& n) const;
        Tone PunctualityTone(double delayMin) const;
        std::wstring DeltaText(double delayMin) const;
        void Emit(const std::function<std::wstring()>& make, Tone tone, EventKind kind); // built once per language

        const Config::Settings* m_Settings = nullptr;
        Config::Schedule m_Sched;
        std::vector<ProviderFlight> m_Prov;
        std::map<std::string, FlightState> m_States;
        std::deque<Config::Airport> m_ExtraAirports; // airports only known from flight data (stable addresses)
        int m_InstantiatedDay = 0;
        bool m_Dirty = true;
        bool m_FeedHealthy = false;
        bool m_EventsArmed = false;
        std::vector<FlightEvent> m_Events;
        std::function<void(const FlightState&)> m_OnCompleted;
        std::map<std::string, RestoredFlight> m_Restored;
        std::map<std::string, TrackLog> m_DayTracks;
        int m_TrackDay = 0;
        TrackPointFn m_OnTrackPoint;
    };

    std::wstring FormatAltitude(double ft);
    std::wstring FormatIdent(const std::string& ident); // "PAG4330" -> "PAG 4330"
    std::wstring AircraftName(const std::string& icaoType);
    std::wstring TitleCase(const std::wstring& s);
}
