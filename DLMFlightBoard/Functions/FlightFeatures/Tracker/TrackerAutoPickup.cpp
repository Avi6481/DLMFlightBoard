#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    // Any flight by a tracked operator (PAG = Perimeter) heading into or out of the mine is added
    // even if nobody typed it into the schedule - free, from ADS-B alone.
    // The airport an aircraft is coming down into, if it's low and descending close to one that
    // isn't home (or already on the ground there). PAG 4310 on 16 Nov 2026 flew north past
    // Sudbury to line up for its runway: pointed at the mine, but landing in Sudbury.
    const Config::Airport* LandingElsewhere(const Config::Settings& st, const Aircraft& a)
    {
        const Config::Airport* home = st.Home();
        if (!home || !a.HasPos)
            return nullptr;
        if (Geo::DistNm(a.Ll(), home->Ll()) < 40)
            return nullptr;
        for (const auto& ap : st.Airports)
        {
            if (!ap.HasCoords || ap.Code == home->Code)
                continue;
            double d = Geo::DistNm(a.Ll(), ap.Ll());
            if (a.OnGround && d < 5)
                return &ap;
            if (a.OnGround || d > 30 || !a.HasAlt)
                continue;
            double agl = a.AltFt - ap.ElevFt;
            // descending, or low and not climbing (a departure climbing out doesn't count)
            if (agl < 7000 && (a.VsFpm < -300 || (agl < 3000 && a.VsFpm < 200)))
                return &ap;
        }
        return nullptr;
    }

    void AutoPickup(double now, const std::vector<const Aircraft*>& live, std::unordered_set<std::string>& usedHex)
    {
        const Config::Airport* home = Config::g_Settings.Home();
        if (!home || Config::g_Settings.CallsignPrefixes.empty())
            return;
        LocalDate today = LocalDateOf(now);
        LocalDate yesterday = AddDays(today, -1);
        for (const Aircraft* a : live)
        {
            if (usedHex.count(a->Hex) || a->Callsign.empty())
                continue;
            bool prefix = false;
            for (const auto& p : Config::g_Settings.CallsignPrefixes)
                if (!p.empty() && a->Callsign.rfind(p, 0) == 0)
                    prefix = true;
            if (!prefix || !a->Airborne() || !a->HasTrack || !a->HasGs || a->Gs < 80 || now - a->PosTime > 90)
                continue;

            // Already on the board under this callsign and still flying?
            bool known = false;
            for (const auto& kv : g_States)
            {
                const FlightState& s = kv.second;
                if (s.Date.Key() < yesterday.Key() || s.Phase == Phase::Landed || s.Phase == Phase::Cancelled)
                    continue;
                if (NormalizeReg(s.Def.Callsign) == a->Callsign)
                    known = true;
            }
            if (known)
                continue;

            Geo::LL p = a->Ll();
            double dHome = Geo::DistNm(p, home->Ll());
            Geo::LL first = a->Trail.empty() ? p : Geo::LL{a->Trail.front().Lat, a->Trail.front().Lon};
            bool inbound = dHome > 3 && dHome < 320 &&
                           std::fabs(Geo::AngleDiff(a->Track, Geo::BearingDeg(p, home->Ll()))) < 20;
            if (inbound && LandingElsewhere(Config::g_Settings, *a))
                inbound = false; // landing somewhere else first
            if (inbound)
            {
                // A stop on the way (PAG 4330 flies Toronto -> North Bay -> here under one callsign):
                // it isn't coming here yet. It's picked up when it leaves the stop.
                for (const auto& ap : Config::g_Settings.Airports)
                {
                    if (!ap.HasCoords || ap.Code == home->Code)
                        continue;
                    double dAp = Geo::DistNm(p, ap.Ll());
                    if (dAp > 5 && dAp < dHome - 15 &&
                        std::fabs(Geo::AngleDiff(a->Track, Geo::BearingDeg(p, ap.Ll()))) < 12)
                    {
                        inbound = false;
                        break;
                    }
                }
            }
            // Coverage near the strip starts ~25 NM out, so a departure is often first seen there.
            bool outbound = dHome < 120 && Geo::DistNm(first, home->Ll()) < 45 &&
                            std::fabs(Geo::AngleDiff(a->Track, Geo::BearingDeg(home->Ll(), p))) < 45;
            // After a restart the aircraft has no history here, and mid-flight it can point at a
            // town on the way rather than the mine (PAG 4310 climbing out of Sudbury flies straight at
            // Timmins). Today's saved path says where this leg started and that it's coming here:
            // pick it back up if the aircraft is where that path left off, still heading in.
            std::string resumeKey;
            const Config::Airport* resumeFrom = nullptr;
            if (!inbound && !outbound && dHome > 45 && !LandingElsewhere(Config::g_Settings, *a))
            {
                std::string prefixKey = "auto|" + a->Callsign + "|" + DateKey(today) + "|in";
                for (const auto& kv : g_DayTracks)
                {
                    const TrackLog& t = kv.second;
                    if (kv.first.rfind(prefixKey, 0) != 0 || g_States.count(kv.first) || t.Pts.empty() || t.To != home->Code)
                        continue;
                    Geo::LL last = t.Pts.back();
                    if (Geo::DistNm(last, p) < 40 && dHome <= Geo::DistNm(last, home->Ll()) + 10)
                    {
                        resumeKey = kv.first;
                        resumeFrom = Config::g_Settings.FindAirport(t.From);
                    }
                }
                if (!resumeKey.empty())
                    inbound = true;
            }
            if (!inbound && !outbound)
                continue;

            const Config::Airport* other = resumeFrom;
            double best = 1e9;
            for (const auto& ap : Config::g_Settings.Airports)
            {
                if (resumeFrom)
                    break;
                if (!ap.HasCoords || ap.Code == home->Code)
                    continue;
                if (inbound)
                {
                    double d = Geo::DistNm(p, ap.Ll());
                    double behind = std::fabs(Geo::AngleDiff(Geo::BearingDeg(p, ap.Ll()), a->Track + 180));
                    double score = d < 12 ? d : (behind < 25 ? 100 + d : (Geo::DistNm(first, ap.Ll()) < 30 ? 1000 + d : 1e9));
                    if (score < best)
                    {
                        best = score;
                        other = &ap;
                    }
                }
                else
                {
                    double off = std::fabs(Geo::AngleDiff(Geo::BearingDeg(home->Ll(), ap.Ll()), a->Track));
                    if (off < 20 && off < best)
                    {
                        best = off;
                        other = &ap;
                    }
                }
            }
            if (!other && outbound)
                continue; // can't name where it's going
            if (!other)
            {
                g_ExtraAirports.push_back(Config::Airport());
                Config::Airport& x = g_ExtraAirports.back();
                x.Code = "";
                x.City = L"—";
                x.Name = L"First seen in flight";
                x.Lat = first.Lat;
                x.Lon = first.Lon;
                x.ShowOnMap = false;
                other = &x;
            }

            // Same callsign again today (a later leg): number it rather than skip it.
            std::string key = "auto|" + a->Callsign + "|" + DateKey(today) + (inbound ? "|in" : "|out");
            if (!resumeKey.empty())
                key = resumeKey; // carry on the same path
            // (a new leg also skips paths saved earlier today, so two legs never share one line)
            auto taken = [&](const std::string& k)
            { return g_States.count(k) || (k != resumeKey && g_DayTracks.count(k)); };
            for (int leg = 2; taken(key) && leg < 10; ++leg)
                key = "auto|" + a->Callsign + "|" + DateKey(today) + (inbound ? "|in" : "|out") + std::to_string(leg);
            if (g_States.count(key))
                continue;
            FlightState& s = g_States[key];
            s.Key = key;
            s.IsAuto = true;
            s.Date = today;
            s.Def.Flight = Narrow(FormatIdent(a->Callsign));
            s.Def.Callsign = a->Callsign;
            s.Def.Registration = a->Reg;
            s.Def.Aircraft = AircraftName(a->Type);
            s.From = inbound ? other : home;
            s.To = inbound ? home : other;
            s.Def.From = s.From->Code;
            s.Def.To = s.To->Code;
            double gs = std::max(a->Gs, 120.0);
            s.SchedDep = a->Trail.empty() ? now : a->Trail.front().T;
            s.SchedArr = s.SchedDep + Geo::DistNm(s.From->Ll(), s.To->Ll()) / gs * 3600.0 + Config::g_Settings.ApproachPadMin * 60.0;
            s.EstDep = s.SchedDep;
            s.EstArr = s.SchedArr;
            ApplyFix(s, *a, now);
            usedHex.insert(a->Hex);
            Log(L"picked up %S (%s -> %s) from ADS-B", a->Callsign.c_str(), s.From->City.c_str(), s.To->City.c_str());
            Emit([&]
                 { return FormatIdent(a->Callsign) +
                          (inbound ? Lang::T(L" from ", L" de ") + City(s.From) + Lang::T(L" is on its way in", L" est en route vers ici")
                                   : Lang::T(L" to ", L" vers ") + City(s.To) + Lang::T(L" has departed", L" a décollé")); }, Tone::Info, inbound ? EventKind::PickedUp : EventKind::Departed);
        }
    }
}
