#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    void BuildNext(double now, NextFlight& n)
    {
        n = NextFlight();
        const Config::Airport* home = Config::g_Settings.Home();
        const FlightState* best = nullptr;
        for (const auto& kv : g_States)
        {
            const FlightState& s = kv.second;
            if (s.From != home || !s.To)
                continue;
            if (s.Phase != Phase::Scheduled)
                continue;
            if (now > s.EstDep + 3 * 3600)
                continue;
            if (!best || s.EstDep < best->EstDep)
                best = &s;
        }
        if (best)
        {
            BoardRow r = MakeRow(*best, now, true);
            n.Valid = true;
            n.Key = best->Key;
            n.Flight = r.Flight;
            n.Aircraft = best->Def.Aircraft;
            n.DestCity = r.Place;
            n.DestCode = best->Def.To;
            n.SchedDep = best->SchedDep;
            n.EstDep = best->EstDep;
            n.EstArr = best->EstArr;
            n.Status = r.Status;
            n.StatusTone = r.StatusTone;
            n.TimeTone = r.EstTone;
            n.Pulse = r.Pulse;
            double delay = (best->EstDep - best->SchedDep) / 60.0;
            double mins = (best->EstDep - now) / 60.0;
            std::wstring cd;
            if (best->NoUpdate)
            {
                cd = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
            }
            else if (mins > 0.5)
            {
                int m = (int)std::ceil(mins);
                wchar_t b[32];
                if (m >= 60)
                    swprintf_s(b, Lang::T(L"IN %dH %02dM", L"DANS %d H %02d"), m / 60, m % 60);
                else
                    swprintf_s(b, Lang::T(L"IN %d MIN", L"DANS %d MIN"), m);
                cd = b;
            }
            else
            {
                cd = Lang::T(L"DEPARTING NOW", L"DÉPART IMMINENT");
            }
            if (!best->NoUpdate && delay > Config::g_Settings.OnTimeToleranceMin)
                cd = DeltaText(delay) + L"  ·  " + cd;
            n.Countdown = cd;
            n.CountdownTone = best->NoUpdate ? Tone::Muted : PunctualityTone(delay);

            if (const FlightState* in = InboundOf(*best))
            {
                n.AircraftKey = in->Key;
                n.AircraftFrom = in->From ? TitleCase(in->From->City) : L"";
                std::wstring fl = Widen(in->Def.Flight);
                switch (in->Phase)
                {
                    case Phase::Scheduled:
                        n.AircraftPhase = 1;
                        n.AircraftText = fl + Lang::T(L" leaves ", L" quitte ") + n.AircraftFrom + Lang::T(L" ", L" à ") +
                                         FormatHHMM(in->EstDep) + Lang::T(L"  ·  lands here ", L"  ·  atterrit ici ") +
                                         FormatHHMM(in->EstArr);
                        break;
                    case Phase::Airborne:
                    case Phase::Approach:
                    {
                        n.AircraftPhase = 2;
                        n.AircraftProgress = in->Progress;
                        std::wstring dist;
                        if (in->HasFix && in->Geo())
                        {
                            double age = std::max(0.0, now - in->LastPosTime);
                            double d = std::max(0.0, Geo::DistNm(in->LastPos, home->Ll()) -
                                                         std::max(in->LastGs, 90.0) * age / 3600.0);
                            dist = Lang::T(L"", L"à ") + std::to_wstring((int)std::lround(d)) + Lang::T(L" NM out  ·  ", L" NM  ·  ");
                        }
                        n.AircraftText = fl + Lang::T(L" from ", L" de ") + n.AircraftFrom + L"  ·  " + dist +
                                         Lang::T(L"lands ", L"atterrit ") + FormatHHMM(in->EstArr);
                        break;
                    }
                    case Phase::Landed:
                        n.AircraftPhase = 3;
                        n.AircraftText = in->ArrivalTimeUnknown
                                             ? std::wstring(Lang::T(L"On the ground here", L"Au sol ici"))
                                             : fl + (in->ArrivalEstimated ? Lang::T(L" arrived about ", L" arrivé vers ") : Lang::T(L" landed ", L" a atterri à ")) +
                                                   FormatHHMM(in->ActualArr) + Lang::T(L"  ·  on the ground here", L"  ·  au sol ici");
                        break;
                    case Phase::Cancelled:
                        n.AircraftPhase = 4;
                        n.AircraftText = fl + Lang::T(L" from ", L" de ") + n.AircraftFrom +
                                         Lang::T(L" is cancelled  ·  check with dispatch", L" est annulé  ·  voir la répartition");
                        break;
                }
            }
            return;
        }

        // Nothing left today: the next operating day.
        LocalDate today = LocalDateOf(now);
        for (int off = 1; off <= 7; ++off)
        {
            LocalDate d = AddDays(today, off);
            std::string ds = DateString(d);
            const Config::ScheduledFlight* f = nullptr;
            double t = 0;
            for (const auto& c : g_Sched.Flights)
            {
                if (c.From != home->Code || c.Status == "CANCELLED")
                    continue;
                if (!c.Date.empty() ? c.Date != ds
                                    : (!c.Days.empty() && std::find(c.Days.begin(), c.Days.end(), d.Wday) == c.Days.end()))
                    continue;
                double ct = LocalEpoch(d, c.DepMin);
                if (!f || ct < t)
                {
                    f = &c;
                    t = ct;
                }
            }
            if (!f)
                continue;
            const Config::Airport* to = Config::g_Settings.FindAirport(f->To);
            n.Valid = true;
            n.LaterDay = true;
            n.Key = "later|" + f->Flight;
            n.Flight = Widen(f->Flight);
            n.Aircraft = f->Aircraft;
            n.DestCode = f->To;
            if (!f->Route.empty())
            {
                n.DestCity = Lang::Upper(f->Route);
            }
            else
            {
                n.DestCity = to ? to->City : Widen(f->To);
            }
            n.DayLabel = off == 1 ? Lang::T(L"TOMORROW", L"DEMAIN") : Lang::Day(d.Wday);
            n.SchedDep = n.EstDep = t;
            n.EstArr = LocalEpoch(d, f->ArrMin);
            n.Status = Lang::T(L"SCHEDULED", L"PRÉVU");
            n.StatusTone = Tone::Neutral;
            n.TimeTone = Tone::Neutral;
            n.Countdown = n.DayLabel;
            n.CountdownTone = Tone::Neutral;
            return;
        }
    }
}
