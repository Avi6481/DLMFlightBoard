#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    void Build(double now, const std::vector<Aircraft>& traffic, ViewModel& vm)
    {
        vm = ViewModel(); // every list is rebuilt from scratch (overhead and upcoming used to pile up)
        vm.Notice = g_Sched.Notice;
        const Config::Airport* home = Config::g_Settings.Home();
        if (!home)
            return;

        std::unordered_map<std::string, const Aircraft*> byHex;
        for (const auto& a : traffic)
            byHex[a.Hex] = &a;
        std::unordered_set<std::string> trackedHex;

        BuildNext(now, vm.Next);
        BuildTracks(now, vm);
        BuildTrips(now, vm);
        vm.Night = false;

        for (const auto& kv : g_States)
        {
            const FlightState& s = kv.second;
            if (!s.From || !s.To)
                continue;
            bool arrival = s.To == home, departure = s.From == home;

            if (arrival)
            {
                if (s.Phase == Phase::Scheduled && !s.NoUpdate && (!s.HasProv || !s.Prov.Diverted) && s.EstArr > now &&
                    (vm.NextListedArrival.Time == 0 || s.EstArr < vm.NextListedArrival.Time))
                {
                    vm.NextListedArrival = {Widen(s.Def.Flight), TitleCase(s.From->City), s.EstArr};
                }

                bool show = true;
                if (s.Phase == Phase::Landed)
                    show = now - s.ActualArr < Config::g_Settings.LandedHoldMin * 60;
                else if (s.Phase == Phase::Cancelled)
                    show = now < s.SchedArr + 2 * 3600;
                else if (s.Phase == Phase::Scheduled)
                    show = now < s.EstArr + 3 * 3600;
                if (show)
                    vm.Arrivals.push_back(MakeRow(s, now, false));
            }
            if (departure)
            {
                bool show = true;
                if (s.Phase == Phase::Airborne || s.Phase == Phase::Approach || s.Phase == Phase::Landed)
                    show = now - s.EstDep < Config::g_Settings.DepartedHoldMin * 60;
                else if (s.Phase == Phase::Cancelled)
                    show = now < s.SchedDep + 2 * 3600;
                else
                    show = now < s.EstDep + 3 * 3600;
                if (show)
                    vm.Departures.push_back(MakeRow(s, now, true));
            }

            // ---- map aircraft
            if ((s.Phase != Phase::Airborne && s.Phase != Phase::Approach) || !s.Geo())
                continue;
            MapPlane p;
            p.Key = s.Key;
            p.Tracked = true;
            p.Label = Widen(s.Def.Flight);
            p.HasDest = true;
            p.Dest = s.To->Ll();
            double delay = (s.EstArr - s.SchedArr) / 60.0;
            p.Tone = s.IsAuto ? (s.To == home ? Tone::Accent : Tone::Info) : PunctualityTone(delay);
            auto it = s.Hex.empty() ? byHex.end() : byHex.find(s.Hex);
            if (it != byHex.end() && !s.SignalLost)
            {
                const Aircraft& a = *it->second;
                p.Hex = a.Hex;
                p.Pos = PredictPosition(a, now);
                p.Track = a.Track;
                double age = now - a.PosTime;
                if (age > 90 && a.Airborne())
                {
                    // Between cruise checks: fly it on toward the destination at its last speed.
                    double dLast = Geo::DistNm(a.Ll(), s.To->Ll());
                    double moved = std::min(dLast, std::max(a.HasGs ? a.Gs : 0.0, 90.0) * age / 3600.0);
                    p.Pos = dLast > 0.1 ? Geo::Intermediate(a.Ll(), s.To->Ll(), moved / dLast) : a.Ll();
                    p.Track = Geo::BearingDeg(p.Pos, s.To->Ll());
                }
                p.Line2 = (a.HasAlt ? FormatAltitude(a.AltFt) : std::wstring(L"ALT —")) +
                          (a.HasGs ? L"  ·  " + std::to_wstring((int)std::lround(a.Gs)) + L" KT" : L"");
                trackedHex.insert(a.Hex);
            }
            else if (s.HasFix)
            {
                double age = now - s.LastPosTime;
                double dLast = Geo::DistNm(s.LastPos, s.To->Ll());
                double moved = std::min(dLast, std::max(s.LastGs, 90.0) * age / 3600.0);
                p.Pos = dLast > 0.1 ? Geo::Intermediate(s.LastPos, s.To->Ll(), moved / dLast) : s.LastPos;
                p.Track = Geo::BearingDeg(p.Pos, s.To->Ll());
                p.Estimated = true;
                p.Line2 = Lang::T(L"BELOW RADAR COVERAGE · EST.", L"HORS COUVERTURE RADAR · EST.");
                if (!s.Hex.empty())
                    trackedHex.insert(s.Hex);
            }
            else
            {
                p.Pos = Geo::Intermediate(s.From->Ll(), s.To->Ll(), std::clamp(s.Progress, 0.0, 1.0));
                p.Track = Geo::BearingDeg(p.Pos, s.To->Ll());
                p.Estimated = true;
                p.Line2 = Lang::T(L"NOT TRACKED · EST. POSITION", L"NON SUIVI · POSITION EST.");
            }
            double mins = (s.EstArr - now) / 60.0;
            if (mins < 1.0)
                p.Line3 = Lang::T(L"LANDING NOW", L"ATTERRISSAGE");
            else
                p.Line3 = Lang::T(L"ETA ", L"ARRIVÉE ") + FormatHHMM(s.EstArr) + L"  ·  " + std::to_wstring((int)std::ceil(mins)) + L" MIN";
            vm.Planes.push_back(p);
        }

        // ---- unscheduled aircraft near home + background traffic
        for (const auto& a : traffic)
        {
            if (!a.HasPos || trackedHex.count(a.Hex))
                continue;
            if (now - a.PosTime > 180)
                continue;
            Geo::LL pos = PredictPosition(a, now);
            double dHome = Geo::DistNm(pos, home->Ll());
            bool ground = OnGroundNear(a, home);
            bool approaching = !ground && a.HasTrack &&
                               std::fabs(Geo::AngleDiff(a.Track, Geo::BearingDeg(pos, home->Ll()))) < 60;
            if (Config::g_Settings.AutoDetect && !ground && approaching && dHome < Config::g_Settings.AutoDetectNm &&
                (!a.HasAlt || a.AltFt < Config::g_Settings.AutoDetectMaxAltFt))
            {
                double gs = (a.HasGs && a.Gs > 60) ? a.Gs : 150.0;
                double eta = a.PosTime + dHome / gs * 3600.0 + 120;
                BoardRow r;
                r.Key = "adsb|" + a.Hex;
                r.Flight = !a.Callsign.empty() ? FormatIdent(a.Callsign) : Widen(!a.Reg.empty() ? a.Reg : ToUpperAscii(a.Hex));
                r.Sub = AircraftName(a.Type);
                if (!a.Reg.empty() && !a.Callsign.empty())
                    r.Sub += (r.Sub.empty() ? L"" : L"  ·  ") + Widen(a.Reg);
                r.Place = Lang::T(L"UNSCHEDULED", L"NON PRÉVU");
                r.PlaceSub = Lang::T(L"Detected near ", L"Détecté près de ") + home->Name;
                r.Sched = L"—";
                r.Est = FormatHHMM(eta);
                r.EstTone = Tone::Info;
                r.Status = Lang::T(L"ARRIVING", L"EN APPROCHE");
                r.StatusTone = Tone::Info;
                r.Pulse = true;
                r.Live = true;
                r.Unscheduled = true;
                r.SortKey = eta;
                vm.Arrivals.push_back(r);

                MapPlane p;
                p.Key = r.Key;
                p.Hex = a.Hex;
                p.Pos = pos;
                p.Track = a.Track;
                p.Tracked = true;
                p.Tone = g_Sched.Flights.empty() ? Tone::Accent : Tone::Info;
                p.Label = r.Flight;
                p.Line2 = (a.HasAlt ? FormatAltitude(a.AltFt) : std::wstring(L"ALT —")) +
                          (a.HasGs ? L"  ·  " + std::to_wstring((int)std::lround(a.Gs)) + L" KT" : L"");
                p.Line3 = Lang::T(L"ETA ", L"ARRIVÉE ") + FormatHHMM(eta);
                p.HasDest = true;
                p.Dest = home->Ll();
                vm.Planes.push_back(p);
                continue;
            }
            if (Config::g_Settings.ShowOtherTraffic && dHome < Config::g_Settings.OtherTrafficNm)
            {
                MapPlane p;
                p.Key = "bg|" + a.Hex;
                p.Hex = a.Hex;
                p.Pos = pos;
                p.Track = a.Track;
                p.OnGround = ground;
                p.Tone = Tone::Muted;
                vm.Planes.push_back(p);
            }
        }

        // ---- departures on the coming days (fills the board on quiet days)
        {
            LocalDate today = LocalDateOf(now);
            for (int off = 1; off <= 7 && vm.Upcoming.size() < 8; ++off)
            {
                LocalDate d = AddDays(today, off);
                std::string ds = DateString(d);
                std::vector<std::pair<double, const Config::ScheduledFlight*>> dayList;
                for (const auto& f : g_Sched.Flights)
                {
                    if (f.From != home->Code || f.Status == "CANCELLED")
                        continue;
                    if (!f.Date.empty() ? f.Date != ds
                                        : (!f.Days.empty() && std::find(f.Days.begin(), f.Days.end(), d.Wday) == f.Days.end()))
                        continue;
                    dayList.push_back({LocalEpoch(d, f.DepMin), &f});
                }
                std::sort(dayList.begin(), dayList.end(), [](const auto& x, const auto& y)
                          { return x.first < y.first; });
                for (const auto& [t, f] : dayList)
                {
                    if (vm.Next.LaterDay && Widen(f->Flight) == vm.Next.Flight && t == vm.Next.EstDep)
                        continue; // in the card
                    const Config::Airport* to = Config::g_Settings.FindAirport(f->To);
                    std::wstring dest = !f->Route.empty() ? f->Route : (to ? TitleCase(to->City) : Widen(f->To));
                    vm.Upcoming.push_back({off == 1 ? Lang::T(L"TOMORROW", L"DEMAIN") : Lang::Day(d.Wday), Widen(f->Flight), dest, t});
                    if (vm.Upcoming.size() >= 8)
                        break;
                }
            }
        }

        // ---- airliners passing overhead (the "something cool" when the board is quiet)
        if (Config::g_Settings.ShowOtherTraffic)
            for (const auto& a : traffic)
            {
                if (!a.HasPos || trackedHex.count(a.Hex) || a.Callsign.empty() || a.OnGround)
                    continue;
                if (!a.HasAlt || a.AltFt < 8000 || now - a.PosTime > 120)
                    continue;
                Geo::LL pos = PredictPosition(a, now);
                double d = Geo::DistNm(home->Ll(), pos);
                if (d > Config::g_Settings.OverheadNm)
                    continue;
                OverheadItem it;
                it.Hex = a.Hex;
                it.Callsign = a.Callsign;
                it.Type = AircraftName(a.Type);
                it.AltFt = a.AltFt;
                it.DistNm = d;
                it.Dir = Lang::Compass8((int)std::floor((Geo::BearingDeg(home->Ll(), pos) + 22.5) / 45.0));
                vm.Overhead.push_back(it);
            }
        std::sort(vm.Overhead.begin(), vm.Overhead.end(),
                  [](const OverheadItem& x, const OverheadItem& y)
                  { return x.DistNm < y.DistNm; });
        if (vm.Overhead.size() > 8)
            vm.Overhead.resize(8);

        // ---- night and quiet screens: only the clock and the flights decide - nobody switches them.
        // Nothing to watch when no departure is due within wakeBeforeMin, nothing in or out of home
        // is in the air, nothing landed or left in the last nightAfterLastMin, and no unknown
        // aircraft is heading in. Then it is the night screen between nightFrom and nightTo, and
        // the quiet screen (weather at the mine, the next departure) the rest of the day.
        {
            const Config::Settings& settings = Config::g_Settings;
            double after = settings.NightAfterLastMin * 60.0;
            bool busy = false;
            for (const auto& kv : g_States)
            {
                const FlightState& s = kv.second;
                if (!s.From || !s.To || (s.From != home && s.To != home))
                    continue;
                if (s.Phase == Phase::Airborne || s.Phase == Phase::Approach)
                    busy = true;
                if (s.Phase == Phase::Landed && s.To == home && now - s.ActualArr < after)
                    busy = true;
                if ((s.Phase == Phase::Airborne || s.Phase == Phase::Approach || s.Phase == Phase::Landed) &&
                    s.From == home && now - std::max(s.ActualDep, s.EstDep) < after)
                    busy = true;
            }
            // Still heading in. Landed ones are covered by afterLastFlightMin above, not landedHoldMin.
            for (const auto& r : vm.Arrivals)
                if (r.Unscheduled && !r.Done)
                    busy = true;
            bool soon = vm.Next.Valid && vm.Next.EstDep - now < settings.NightWakeBeforeMin * 60.0;
            LocalDate ld = LocalDateOf(now);
            int mins = (int)std::floor((now - LocalEpoch(ld, 0)) / 60.0);
            bool nightHours = settings.NightFromMin > settings.NightToMin ? (mins >= settings.NightFromMin || mins < settings.NightToMin)
                                                                          : (mins >= settings.NightFromMin && mins < settings.NightToMin);
            bool idle = !busy && !soon;
            vm.Night = settings.NightEnabled && idle && nightHours;
            vm.Quiet = settings.Quiet.Enabled && idle && !vm.Night;
        }

        // ---- what's coming to the mine right now, soonest first (live, schedule or not)
        for (const auto& kv : g_States)
        {
            const FlightState& s = kv.second;
            if (s.To != home || !s.From)
                continue;
            bool flying = s.Phase == Phase::Airborne || s.Phase == Phase::Approach;
            bool justIn = s.Phase == Phase::Landed && s.ActualArr > 0 && now - s.ActualArr < 10 * 60;
            if (!flying && !justIn)
                continue;
            InboundInfo f;
            f.Key = s.Key;
            f.Flight = Widen(s.Def.Flight);
            f.Aircraft = s.Def.Aircraft;
            f.FromCity = s.From->City;
            f.FromCode = s.From->Code;
            f.Eta = flying ? s.EstArr : s.ActualArr;
            f.Left = s.ActualDep > 0 ? s.ActualDep : s.SchedDep;
            f.Estimated = flying ? (s.SignalLost || !s.HasFix) : s.ArrivalEstimated;
            f.Stage = !flying ? 3 : f.Estimated              ? 2
                                : s.Phase == Phase::Approach ? 1
                                                             : 0;
            f.Progress = flying ? s.Progress : 1.0;
            if (flying && s.HasFix)
            {
                double age = std::max(0.0, now - s.LastPosTime);
                f.LastSeen = s.LastPosTime;
                f.AltFt = s.LastAlt;
                f.GsKt = s.LastGs;
                f.DistNm = std::max(0.0, Geo::DistNm(s.LastPos, home->Ll()) - (f.Estimated || age > 90 ? std::max(s.LastGs, 90.0) * age / 3600.0 : 0.0));
            }
            vm.Inbound.push_back(f);
        }
        std::sort(vm.Inbound.begin(), vm.Inbound.end(), [](const InboundInfo& a, const InboundInfo& b)
                  {
        if ((a.Stage == 3) != (b.Stage == 3)) return a.Stage != 3;  // still flying first
        return a.Eta < b.Eta; });

        // ---- what actually came and went today, newest first
        {
            LocalDate today = LocalDateOf(now);
            for (const auto& kv : g_States)
            {
                const FlightState& s = kv.second;
                if (!s.From || !s.To || s.Date.Key() != today.Key())
                    continue;
                if (s.To == home && s.Phase == Phase::Landed && s.ActualArr > 0)
                    vm.Today.push_back({true, Widen(s.Def.Flight), TitleCase(s.From->City), s.ActualArr, s.ArrivalEstimated});
                if (s.From == home && (s.Phase == Phase::Airborne || s.Phase == Phase::Approach || s.Phase == Phase::Landed))
                {
                    double t = s.ActualDep > 0 ? s.ActualDep : s.SchedDep;
                    if (t > 0)
                        vm.Today.push_back({false, Widen(s.Def.Flight), TitleCase(s.To->City), t, s.IsAuto});
                }
            }
            std::sort(vm.Today.begin(), vm.Today.end(), [](const TodayItem& a, const TodayItem& b)
                      { return a.Time > b.Time; });
        }
        vm.HasSchedule = !g_Sched.Flights.empty();

        auto byKey = [](const BoardRow& x, const BoardRow& y)
        { return x.SortKey < y.SortKey; };
        std::stable_sort(vm.Arrivals.begin(), vm.Arrivals.end(), byKey);
        std::stable_sort(vm.Departures.begin(), vm.Departures.end(), byKey);

        const LocalDate today = LocalDateOf(now);
        const LocalDate tomorrow = AddDays(today, 1);
        const auto nextOf = [&](bool arrival, int firstDay) -> ListedMovement
        {
            for (int off = firstDay; off <= 7; ++off)
            {
                LocalDate d = AddDays(today, off);
                std::string ds = DateString(d);
                const Config::ScheduledFlight* best = nullptr;
                double bestT = 0;
                for (const auto& f : g_Sched.Flights)
                {
                    if ((arrival ? f.To : f.From) != home->Code || f.Status == "CANCELLED")
                        continue;
                    if (!f.Date.empty() ? f.Date != ds
                                        : (!f.Days.empty() && std::find(f.Days.begin(), f.Days.end(), d.Wday) == f.Days.end()))
                        continue;
                    double t = LocalEpoch(d, arrival ? f.ArrMin : f.DepMin);
                    if (t <= now)
                        continue;
                    if (!best || t < bestT)
                    {
                        best = &f;
                        bestT = t;
                    }
                }
                if (best)
                {
                    const Config::Airport* other = Config::g_Settings.FindAirport(arrival ? best->From : best->To);
                    std::wstring place = other ? TitleCase(other->City) : Widen(arrival ? best->From : best->To);
                    return {Widen(best->Flight), place, bestT};
                }
            }
            return {};
        };
        const auto nextLine = [&](const ListedMovement& movement, bool arrival) -> std::wstring
        {
            if (movement.Time <= 0)
                return L"";

            const LocalDate day = LocalDateOf(movement.Time);
            const std::wstring when = day.Key() == today.Key()      ? Lang::T(L"later today", L"plus tard aujourd'hui")
                                      : day.Key() == tomorrow.Key() ? Lang::T(L"tomorrow", L"demain")
                                      : Lang::Fr()                  ? Lang::Lower(Lang::Day(day.Wday))
                                                                    : TitleCase(Lang::Day(day.Wday));
            return Lang::T(L"Next: ", L"Prochain : ") + movement.Flight +
                   (arrival ? Lang::T(L" from ", L" de ") : Lang::T(L" to ", L" vers ")) + movement.Place + L"  ·  " + when + L" " +
                   FormatHHMM(movement.Time);
        };
        if (vm.Arrivals.empty())
            vm.NextArrival = nextLine(nextOf(true, 0), true);
        if (vm.Departures.empty())
            vm.NextDeparture = nextLine(nextOf(false, 0), false);

        // Today's arrivals already have tracker state, including cancellations and delays.
        if (vm.NextListedArrival.Time == 0 || LocalDateOf(vm.NextListedArrival.Time).Key() != today.Key())
        {
            const ListedMovement next = nextOf(true, 1);
            if (next.Time > 0 && (vm.NextListedArrival.Time == 0 || next.Time < vm.NextListedArrival.Time))
                vm.NextListedArrival = next;
        }
    }
}
