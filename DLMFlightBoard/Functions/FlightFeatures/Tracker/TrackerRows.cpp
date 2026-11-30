#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    Tone PunctualityTone(double delayMin)
    {
        if (delayMin > Config::g_Settings.OnTimeToleranceMin)
            return Tone::Warn;
        if (delayMin < -Config::g_Settings.OnTimeToleranceMin)
            return Tone::Early;
        return Tone::Good;
    }

    std::wstring DeltaText(double delayMin)
    {
        int m = (int)std::lround(delayMin);
        if (std::fabs(delayMin) <= Config::g_Settings.OnTimeToleranceMin)
            return Lang::T(L"ON TIME", L"À L'HEURE");
        wchar_t buf[48];
        int am = std::abs(m);
        if (Lang::Fr())
        {
            // "RETARD 20 MIN" / "AVANCE 1 H 05"
            if (am >= 60)
                swprintf_s(buf, L"%s %d H %02d", m > 0 ? L"RETARD" : L"AVANCE", am / 60, am % 60);
            else
                swprintf_s(buf, L"%s %d MIN", m > 0 ? L"RETARD" : L"AVANCE", am);
        }
        else
        {
            if (am >= 60)
                swprintf_s(buf, L"%dH %02dM %s", am / 60, am % 60, m > 0 ? L"LATE" : L"EARLY");
            else
                swprintf_s(buf, L"%d MIN %s", am, m > 0 ? L"LATE" : L"EARLY");
        }
        return buf;
    }

    BoardRow MakeRow(const FlightState& s, double now, bool departure)
    {
        BoardRow r;
        r.Key = s.Key;
        r.Flight = Widen(s.Def.Flight);
        r.Sub = s.Def.Aircraft;
        if (!s.Def.Registration.empty())
            r.Sub += (r.Sub.empty() ? L"" : L"  ·  ") + Widen(s.Def.Registration);
        if (r.Sub.empty())
            r.Sub = s.Def.Op;
        const Config::Airport* other = departure ? s.To : s.From;
        r.Place = other ? other->City : Widen(departure ? s.Def.To : s.Def.From);
        r.PlaceSub = other ? other->Name + (other->Code.empty() ? L"" : L"  ·  " + Widen(other->Code)) : L"";
        if (!s.Def.Route.empty())
        {
            // Multi-stop departures show the whole trip in the big line ("NORTH BAY → TORONTO").
            if (departure)
            {
                r.Place = Lang::Upper(s.Def.Route);
            }
            else
            {
                r.PlaceSub = s.Def.Route;
            }
        }
        r.Live = s.HasFix && !s.SignalLost && !s.Hex.empty();

        // The people in the room are leaving: for a departure, say where its aircraft is; for an
        // arrival, say which departure it turns into.
        if (departure && s.Phase == Phase::Scheduled)
        {
            if (const FlightState* in = InboundOf(s))
            {
                switch (in->Phase)
                {
                    case Phase::Landed:
                        r.PlaceSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->Def.Flight) +
                                     (in->ArrivalEstimated ? Lang::T(L" has arrived", L" arrivé") : Lang::T(L" has landed", L" posé"));
                        r.PlaceSubTone = Tone::Good;
                        break;
                    case Phase::Airborne:
                    case Phase::Approach:
                        r.PlaceSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->Def.Flight) + Lang::T(L"  ·  lands ", L"  ·  atterrit ") +
                                     FormatHHMM(in->EstArr);
                        r.PlaceSubTone = Tone::Info;
                        break;
                    case Phase::Cancelled:
                        r.PlaceSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->Def.Flight) + Lang::T(L" cancelled", L" annulé");
                        r.PlaceSubTone = Tone::Bad;
                        break;
                    default:
                        r.PlaceSub = Lang::T(L"Inbound due ", L"Vol entrant prévu ") + FormatHHMM(in->EstArr);
                        r.PlaceSubTone = Tone::Muted;
                        break;
                }
            }
        }
        else if (!departure && s.Phase != Phase::Cancelled)
        {
            if (const FlightState* out = OutboundOf(s))
            {
                r.PlaceSub = Lang::T(L"Next departure ", L"Prochain départ ") + Widen(out->Def.Flight) + L"  ·  " + FormatHHMM(out->EstDep);
                r.PlaceSubTone = Tone::Neutral;
            }
        }

        double sched = departure ? s.SchedDep : s.SchedArr;
        double est = departure ? s.EstDep : s.EstArr;
        double delay = (est - sched) / 60.0;
        r.Sched = s.IsAuto ? L"—" : FormatHHMM(sched);
        r.Est = FormatHHMM(est);
        r.SortKey = (s.Phase == Phase::Cancelled) ? sched : est;
        bool trackable = (s.HasIds() || s.AutoMatched || s.HasProv) && (g_FeedHealthy || s.HasProv);
        const std::string& st = s.Def.Status;
        r.Done = s.Phase == Phase::Landed || s.Phase == Phase::Cancelled ||
                 (departure && (s.Phase == Phase::Airborne || s.Phase == Phase::Approach));

        if (s.Phase == Phase::Cancelled)
        {
            r.Status = Lang::T(L"CANCELLED", L"ANNULÉ");
            r.StatusTone = Tone::Bad;
            r.Est = L"—";
            r.EstTone = Tone::Muted;
            r.Delta = s.Def.Remark;
            r.DeltaTone = Tone::Muted;
            return r;
        }
        if (s.HasProv && s.Prov.Diverted)
        {
            r.Status = Lang::T(L"DIVERTED", L"DÉROUTÉ");
            r.StatusTone = Tone::Bad;
            r.EstTone = Tone::Muted;
            r.Delta = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
            r.DeltaTone = Tone::Muted;
            r.Done = true;
            return r;
        }

        r.EstTone = PunctualityTone(delay);
        r.Delta = DeltaText(delay);
        r.DeltaTone = r.EstTone;
        if (s.IsAuto)
        {
            r.EstTone = Tone::Info;
            r.Delta = Lang::T(L"NOT ON TODAY'S SCHEDULE", L"HORS HORAIRE AUJOURD'HUI");
            r.DeltaTone = Tone::Muted;
            r.Unscheduled = true;
        }

        if (s.NoUpdate)
        {
            r.Status = Lang::T(L"NO UPDATE", L"SANS INFO");
            r.StatusTone = Tone::Neutral;
            r.Est = L"—";
            r.EstTone = Tone::Muted;
            r.Delta = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
            r.DeltaTone = Tone::Muted;
            r.SortKey = sched;
            return r;
        }
        if (s.Phase == Phase::Landed && s.ArrivalTimeUnknown)
        {
            r.Status = Lang::T(L"ARRIVED", L"ARRIVÉ");
            r.StatusTone = Tone::Info;
            r.Est = L"—";
            r.EstTone = Tone::Muted;
            r.Delta = L"";
            r.Progress = departure ? 1.0 : -1.0;
            return r;
        }

        if (!departure)
        {
            switch (s.Phase)
            {
                case Phase::Landed:
                    r.Status = s.ArrivalEstimated ? Lang::T(L"ARRIVED", L"ARRIVÉ") : Lang::T(L"LANDED", L"ATTERRI");
                    r.StatusTone = Tone::Info;
                    break;
                case Phase::Approach:
                    r.Status = Lang::T(L"ARRIVING", L"EN APPROCHE");
                    r.StatusTone = s.IsAuto ? Tone::Info : r.EstTone;
                    r.Pulse = true;
                    r.Progress = s.Progress;
                    break;
                case Phase::Airborne:
                    r.Status = Lang::T(L"EN ROUTE", L"EN VOL");
                    r.StatusTone = s.IsAuto ? Tone::Info : r.EstTone;
                    r.Progress = s.Progress;
                    break;
                default:
                    if (st == "DELAYED" || delay > Config::g_Settings.OnTimeToleranceMin)
                    {
                        r.Status = Lang::T(L"DELAYED", L"RETARDÉ");
                        r.StatusTone = Tone::Warn;
                    }
                    else if (trackable || st == "ON TIME")
                    {
                        r.Status = Lang::T(L"ON TIME", L"À L'HEURE");
                        r.StatusTone = Tone::Good;
                    }
                    else
                    {
                        r.Status = now > s.SchedDep ? Lang::T(L"EXPECTED", L"ATTENDU") : Lang::T(L"SCHEDULED", L"PRÉVU");
                        r.StatusTone = Tone::Neutral;
                        r.EstTone = Tone::Neutral;
                        r.Delta = L"";
                    }
                    break;
            }
        }
        else
        {
            switch (s.Phase)
            {
                case Phase::Airborne:
                case Phase::Approach:
                case Phase::Landed:
                    r.Status = s.Phase == Phase::Landed ? Lang::T(L"ARRIVED", L"ARRIVÉ") : Lang::T(L"DEPARTED", L"PARTI");
                    r.StatusTone = Tone::Info;
                    r.Progress = s.Phase == Phase::Landed ? 1.0 : s.Progress;
                    r.Delta = (s.Phase == Phase::Landed ? Lang::T(L"ARRIVED ", L"ARRIVÉ ") : Lang::T(L"ARRIVES ", L"ARRIVÉE ")) +
                              FormatHHMM(s.EstArr);
                    r.DeltaTone = Tone::Info;
                    break;
                default:
                {
                    const FlightState* in = InboundOf(s);
                    if (st == "DELAYED" || delay > Config::g_Settings.OnTimeToleranceMin)
                    {
                        r.Status = Lang::T(L"DELAYED", L"RETARDÉ");
                        r.StatusTone = Tone::Warn; // the aircraft line under the city says why
                    }
                    else if (trackable || st == "ON TIME" ||
                             (in && (in->Phase == Phase::Airborne || in->Phase == Phase::Approach ||
                                     in->Phase == Phase::Landed || ((in->HasIds() || in->AutoMatched) && g_FeedHealthy))))
                    {
                        r.Status = Lang::T(L"ON TIME", L"À L'HEURE");
                        r.StatusTone = Tone::Good;
                    }
                    else
                    {
                        r.Status = Lang::T(L"SCHEDULED", L"PRÉVU");
                        r.StatusTone = Tone::Neutral;
                        r.EstTone = Tone::Neutral;
                        r.Delta = L"";
                    }
                    // What people in the lounge actually want: how long until they go.
                    double mins = (s.EstDep - now) / 60.0;
                    if (mins > 0.5 && mins < 180)
                    {
                        int m = (int)std::ceil(mins);
                        wchar_t cd[32];
                        if (m >= 60)
                            swprintf_s(cd, Lang::T(L"IN %dH %02dM", L"DANS %d H %02d"), m / 60, m % 60);
                        else
                            swprintf_s(cd, Lang::T(L"IN %d MIN", L"DANS %d MIN"), m);
                        r.Delta = r.Delta.empty() ? std::wstring(cd) : r.Delta + L"  ·  " + cd;
                    }
                    break;
                }
            }
        }
        if (!s.Def.Remark.empty() && r.Delta.empty())
        {
            r.Delta = s.Def.Remark;
            r.DeltaTone = Tone::Muted;
        }
        return r;
    }
}
