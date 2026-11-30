#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    const Config::Airport* AirportFor(const std::string& code, const std::wstring& city)
    {
        if (const Config::Airport* a = Config::g_Settings.FindAirport(code))
            return a;
        for (const auto& a : g_ExtraAirports)
            if (a.Code == code)
                return &a;
        Config::Airport a;
        a.Code = code;
        a.City = city.empty() ? Widen(code) : city;
        a.Name = TitleCase(a.City);
        a.HasCoords = false;
        a.ShowOnMap = false;
        g_ExtraAirports.push_back(a);
        Log(L"airport %S is not in settings.json - its flights are listed but not drawn on the map", code.c_str());
        return &g_ExtraAirports.back();
    }

    void Instantiate(double now)
    {
        LocalDate today = LocalDateOf(now);
        if (!g_Dirty && today.Key() == g_InstantiatedDay)
            return;
        g_Dirty = false;
        g_InstantiatedDay = today.Key();
        const Config::Airport* home = Config::g_Settings.Home();
        LocalDate yesterday = AddDays(today, -1);

        auto restore = [&](FlightState& s)
        {
            auto r = g_Restored.find(s.Key);
            if (r == g_Restored.end())
                return;
            if (r->second.Cancelled)
            {
                s.Phase = Phase::Cancelled; // already logged; stays cancelled while the data says so
                return;
            }
            s.Phase = Phase::Landed;
            s.ActualDep = r->second.ActualDep;
            s.ActualArr = r->second.ActualArr > 0 ? r->second.ActualArr : s.SchedArr;
            s.ArrivalEstimated = r->second.Estimated;
            s.Progress = 1;
        };

        std::set<std::string> keep;
        // 1. Hand-entered schedule (schedule.json).
        for (int offset = -1; offset <= 0; ++offset)
        {
            LocalDate d = AddDays(today, offset);
            std::string ds = DateString(d);
            for (const auto& f : g_Sched.Flights)
            {
                if (!f.Date.empty())
                {
                    if (f.Date != ds)
                        continue;
                }
                else if (!f.Days.empty())
                {
                    if (std::find(f.Days.begin(), f.Days.end(), d.Wday) == f.Days.end())
                        continue;
                }
                double dep = LocalEpoch(d, f.DepMin);
                double arr = LocalEpoch(d, f.ArrMin);
                if (offset < 0 && arr + 6 * 3600 < now)
                    continue;
                std::string key = f.Flight + "|" + DateKey(d);
                keep.insert(key);
                FlightState& s = g_States[key];
                bool fresh = s.Key.empty();
                s.Key = key;
                s.Def = f;
                s.Date = d;
                s.From = Config::g_Settings.FindAirport(f.From);
                s.To = Config::g_Settings.FindAirport(f.To);
                s.SchedDep = dep;
                s.SchedArr = arr;
                s.HasProv = false;
                if (fresh)
                {
                    s.EstDep = dep;
                    s.EstArr = arr;
                    restore(s);
                }
            }
        }

        // 2. FlightAware flights: enrich a matching schedule entry, or add the flight.
        for (auto& kv : g_States)
            if (kv.first.rfind("fa|", 0) != 0)
                kv.second.HasProv = false;
        for (const auto& pf : g_Prov)
        {
            if (!home || (pf.Origin != home->Code && pf.Destination != home->Code))
                continue;
            double dep = pf.SchedOut > 0 ? pf.SchedOut : pf.SchedIn - 3600;
            double arr = pf.SchedIn > 0 ? pf.SchedIn : dep + 3600;
            if (arr + 12 * 3600 < now)
                continue;
            LocalDate d = LocalDateOf(dep);
            FlightState* match = nullptr;
            for (auto& kv : g_States)
            {
                FlightState& s = kv.second;
                if (s.Date.Key() != d.Key() || s.Def.From != pf.Origin || s.Def.To != pf.Destination)
                    continue;
                if (!keep.count(kv.first) && !s.IsAuto)
                    continue;
                bool same = (!s.Def.Callsign.empty() && NormalizeReg(s.Def.Callsign) == NormalizeReg(pf.Callsign)) ||
                            NormalizeReg(s.Def.Flight) == NormalizeReg(pf.Ident);
                if (same)
                {
                    match = &s;
                    break;
                }
            }
            if (match)
            {
                match->HasProv = true;
                match->Prov = pf;
                if (match->Def.Callsign.empty())
                    match->Def.Callsign = pf.Callsign;
                continue;
            }
            std::string key = "fa|" + pf.Id;
            keep.insert(key);
            FlightState& s = g_States[key];
            bool fresh = s.Key.empty();
            s.Key = key;
            s.Def = Config::ScheduledFlight();
            s.Def.Flight = Narrow(FormatIdent(pf.Ident));
            s.Def.From = pf.Origin;
            s.Def.To = pf.Destination;
            s.Def.Callsign = pf.Callsign;
            s.Def.Registration = pf.Registration;
            s.Def.Aircraft = AircraftName(pf.AircraftType);
            s.Date = d;
            s.From = AirportFor(pf.Origin, pf.OriginCity);
            s.To = AirportFor(pf.Destination, pf.DestinationCity);
            s.SchedDep = dep;
            s.SchedArr = arr;
            s.HasProv = true;
            s.Prov = pf;
            if (fresh)
            {
                s.EstDep = dep;
                s.EstArr = arr;
                restore(s);
            }
        }

        // 3. Flights picked up from ADS-B stay until tomorrow.
        for (const auto& kv : g_States)
            if (kv.second.IsAuto && kv.second.Date.Key() >= yesterday.Key())
                keep.insert(kv.first);

        for (auto it = g_States.begin(); it != g_States.end();)
        {
            if (!keep.count(it->first))
                it = g_States.erase(it);
            else
                ++it;
        }
    }
}
