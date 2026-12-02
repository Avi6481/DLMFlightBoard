#pragma once
#include "FileManager/Schedule.h"
#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Provider/AeroApi.h"
#include "Functions/FlightFeatures/Traffic/Aircraft.h"
#include "Functions/Globals/Tone.h"

namespace Features::Flights
{
    enum class Phase
    {
        Scheduled,
        Airborne,
        Approach,
        Landed,
        Cancelled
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
        bool FromFlightAware = false; // the last fix came from FlightAware's track, not ADS-B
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
        std::string Key; // stable identity, used by the UI to animate the row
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
        std::string Hex; // live aircraft (the map smooths its motion); empty for estimated positions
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

    struct ListedMovement
    {
        std::wstring Flight, Place;
        double Time = 0;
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

    struct FlightEvent
    {
        std::wstring Text, TextFr; // the same notification in English and French
        Tone Tone = Tone::Info;
        EventKind Kind = EventKind::Info;
    };

    // Everything the board and the map show about flights, in one language.
    struct ViewModel
    {
        std::vector<BoardRow> Arrivals, Departures;
        std::vector<MapPlane> Planes;
        std::wstring Notice;
        std::wstring ScheduleError;
        std::wstring NextArrival, NextDeparture; // shown when a section is empty
        NextFlight Next;
        ListedMovement NextListedArrival;
        std::vector<OverheadItem> Overhead;
        struct Upcoming
        {
            std::wstring Day, Flight, Dest;
            double Dep = 0;
        };
        std::vector<Upcoming> Upcoming;   // next departures on the coming days
        std::vector<DayTrack> Tracks;     // every flight in or out of home today
        bool Night = false;               // night hours, nothing flying, nothing leaving soon: the night screen
        bool Quiet = false;               // the same in the day: the quiet screen
        std::vector<InboundInfo> Inbound; // on its way to the mine now (or just arrived)
        std::vector<TodayItem> Today;     // arrivals and departures seen today, newest first
        bool HasSchedule = false;         // schedule.json lists flights (optional)

        // The airports each of today's unfinished flights goes through, start to end of its trip,
        // e.g. {CDT9, CYTS, CYYB, CYYZ}. The map makes room for them.
        std::vector<std::vector<std::string>> Trips;
    };

    // A flight already finished earlier today (read back from the delay log after a restart).
    struct RestoredFlight
    {
        double ActualDep = 0, ActualArr = 0;
        bool Cancelled = false, Estimated = false;
    };
}
