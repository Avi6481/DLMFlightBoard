#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    Config::Schedule g_Sched;
    std::vector<ProviderFlight> g_Prov;
    std::map<std::string, FlightState> g_States;
    std::deque<Config::Airport> g_ExtraAirports;
    int g_InstantiatedDay = 0;
    bool g_Dirty = true;
    bool g_FeedHealthy = false;
    bool g_EventsArmed = false;
    std::vector<FlightEvent> g_Events;
    std::function<void(const FlightState&)> g_OnCompleted;
    std::map<std::string, RestoredFlight> g_Restored;
    std::map<std::string, TrackLog> g_DayTracks;
    int g_TrackDay = 0;
    TrackPointFn g_OnTrackPoint;

    void Restore(std::map<std::string, RestoredFlight> done)
    {
        g_Restored = std::move(done);
    }

    void OnCompleted(std::function<void(const FlightState&)> fn)
    {
        g_OnCompleted = std::move(fn);
    }

    void RestoreTracks(int dayKey, std::map<std::string, TrackLog> logs)
    {
        g_TrackDay = dayKey;
        g_DayTracks = std::move(logs);
    }

    void OnTrackPoint(TrackPointFn fn)
    {
        g_OnTrackPoint = std::move(fn);
    }

    const Config::Schedule& GetSchedule()
    {
        return g_Sched;
    }

    std::string DateString(const LocalDate& d)
    {
        char buf[16];
        sprintf_s(buf, "%04d-%02d-%02d", d.Year, d.Month, d.Day);
        return buf;
    }

    std::string DateKey(const LocalDate& d)
    {
        char buf[16];
        sprintf_s(buf, "%04d%02d%02d", d.Year, d.Month, d.Day);
        return buf;
    }

    LocalDate AddDays(const LocalDate& d, int days)
    {
        return LocalDateOf(LocalEpoch(d, 12 * 60 + days * 1440));
    }

    bool OnGroundNear(const Aircraft& a, const Config::Airport* ap)
    {
        if (a.OnGround)
            return true;
        if (a.HasGs && a.Gs < 45)
        {
            if (!a.HasAlt)
                return true;
            double elev = ap ? ap->ElevFt : 0;
            return a.AltFt < elev + 400;
        }
        return false;
    }

    std::wstring City(const Config::Airport* a)
    {
        return a ? TitleCase(a->City) : std::wstring(L"?");
    }

    void SetSchedule(const Config::Schedule& sched)
    {
        g_Sched = sched;
        g_Dirty = true;
    }

    void SetProviderFlights(std::vector<ProviderFlight> flights)
    {
        g_Prov = std::move(flights);
        g_Dirty = true;
    }

    void Update(double now, const std::vector<Aircraft>& traffic, bool feedHealthy)
    {
        g_FeedHealthy = feedHealthy;
        Instantiate(now);

        std::vector<const Aircraft*> live;
        for (const auto& a : traffic)
            if (a.HasPos && now - a.PosTime < 600 + Config::g_Settings.FlightawareWeb.AdsbCruiseMin * 60)
                live.push_back(&a);

        struct Pair
        {
            double Score;
            FlightState* S;
            const Aircraft* A;
            bool Id;
        };
        std::vector<Pair> pairs;
        for (auto& kv : g_States)
        {
            FlightState& s = kv.second;
            if (!s.Geo())
                continue;
            if (s.Phase == Phase::Landed || s.Phase == Phase::Cancelled)
                continue;
            if (now < s.SchedDep - 4 * 3600)
                continue;
            bool hasIds = s.HasIds();
            std::string reg = NormalizeReg(s.Def.Registration);
            std::string cs = NormalizeReg(s.Def.Callsign);
            for (const Aircraft* a : live)
            {
                bool idMatch = hasIds && ((!cs.empty() && a->Callsign == cs) || (!reg.empty() && NormalizeReg(a->Reg) == reg) ||
                                          (!s.Def.Hex.empty() && a->Hex == s.Def.Hex));
                bool autoCand = !hasIds && Config::g_Settings.AutoMatch;
                if (!idMatch && !autoCand)
                    continue;
                double sc = 0;
                if (!Consistent(s, *a, now, idMatch, sc))
                    continue;
                if (s.Hex == a->Hex)
                    sc -= 50; // stick with the aircraft we already have
                pairs.push_back({sc, &s, a, idMatch});
            }
        }
        std::sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y)
                  { return x.Score < y.Score; });
        std::unordered_set<std::string> usedHex;
        std::unordered_map<FlightState*, const Aircraft*> assigned;
        for (const auto& p : pairs)
        {
            if (usedHex.count(p.A->Hex) || assigned.count(p.S))
                continue;
            usedHex.insert(p.A->Hex);
            assigned[p.S] = p.A;
            p.S->AutoMatched = !p.Id;
        }

        // A route-paired aircraft that is still clearly visible but no longer fits the flight was
        // the wrong aircraft: drop it and go back to the schedule instead of treating it as lost.
        for (auto& kv : g_States)
        {
            FlightState& s = kv.second;
            if (!s.AutoMatched || s.Hex.empty() || assigned.count(&s))
                continue;
            if (s.Phase != Phase::Airborne && s.Phase != Phase::Approach)
                continue;
            bool stillVisible = false;
            for (const Aircraft* a : live)
                if (a->Hex == s.Hex && !Lost(a->PosTime, now, a->Source == L"FLIGHTAWARE"))
                    stillVisible = true;
            if (!stillVisible)
                continue;
            Log(L"%s: dropped route match %S (aircraft left the route)", Widen(s.Def.Flight).c_str(), s.Hex.c_str());
            s.Phase = Phase::Scheduled;
            s.Hex.clear();
            s.AutoMatched = false;
            s.HasFix = false;
            s.SignalLost = false;
            s.Eta = 0;
            s.ActualDep = 0;
            s.Progress = -1;
        }

        // A flight picked up as coming here that is now landing somewhere else (a stop, a
        // diversion): it isn't coming here on this leg. Take it off; the next leg is picked up
        // when it leaves.
        for (auto it = g_States.begin(); it != g_States.end();)
        {
            FlightState& s = it->second;
            auto as = assigned.find(&s);
            const Config::Airport* stop = nullptr;
            if (s.IsAuto && s.To == Config::g_Settings.Home() && s.Phase != Phase::Landed && s.Phase != Phase::Cancelled &&
                as != assigned.end())
                stop = LandingElsewhere(Config::g_Settings, *as->second);
            if (!stop)
            {
                ++it;
                continue;
            }
            Log(L"%s: landing in %s, not here - taken off", Widen(s.Def.Flight).c_str(), stop->City.c_str());
            std::wstring flight = Widen(s.Def.Flight);
            const Config::Airport* ap = stop;
            Emit([&]
                 { return flight + Lang::T(L" is landing in ", L" atterrit à ") + City(ap) + Lang::T(L" first", L" d’abord"); }, Tone::Info, EventKind::Info);
            usedHex.erase(as->second->Hex);
            g_DayTracks.erase(it->first);
            it = g_States.erase(it);
        }

        std::unordered_map<std::string, Phase> before;
        for (auto& kv : g_States)
            before[kv.first] = kv.second.Phase;

        for (auto& kv : g_States)
        {
            FlightState& s = kv.second;
            if (!s.From || !s.To)
                continue;
            auto it = assigned.find(&s);
            if (it != assigned.end())
            {
                const Aircraft& a = *it->second;
                if (Lost(a.PosTime, now, a.Source == L"FLIGHTAWARE") && s.HasFix && s.Hex == a.Hex)
                    NoFix(s, now);
                else
                    ApplyFix(s, a, now);
            }
            else
            {
                NoFix(s, now);
            }
        }
        AutoPickup(now, live, usedHex);

        // Arrivals first so departures can wait on their inbound aircraft.
        for (int pass = 0; pass < 2; ++pass)
            for (auto& kv : g_States)
            {
                FlightState& s = kv.second;
                if (!s.From || !s.To)
                    continue;
                bool dependent = InboundOf(s) != nullptr;
                if ((pass == 0) == !dependent)
                    Estimate(s, now, feedHealthy);
            }

        for (auto& kv : g_States)
        {
            auto b = before.find(kv.first);
            if (b == before.end())
                continue; // brand-new (announced by AutoPickup if relevant)
            Announce(kv.second, b->second, now);
            bool done = kv.second.Phase == Phase::Landed || kv.second.Phase == Phase::Cancelled;
            if (g_OnCompleted && done && b->second != kv.second.Phase)
                g_OnCompleted(kv.second);
        }
        g_EventsArmed = true;
        Trace(now);
    }
}
