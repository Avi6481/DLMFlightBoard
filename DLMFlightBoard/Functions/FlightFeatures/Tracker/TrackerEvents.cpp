#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    std::vector<FlightEvent> TakeEvents()
    {
        std::vector<FlightEvent> out;
        out.swap(g_Events);
        return out;
    }

    void Emit(const std::function<std::wstring()>& make, Tone tone, EventKind kind)
    {
        if (!g_EventsArmed)
            return;
        FlightEvent e;
        e.Tone = tone;
        e.Kind = kind;
        {
            Lang::Scope en(Lang::Language::En);
            e.Text = make();
        }
        {
            Lang::Scope fr(Lang::Language::Fr);
            e.TextFr = make();
        }
        g_Events.push_back(std::move(e));
    }

    void Announce(FlightState& s, Phase was, double now)
    {
        const Config::Airport* home = Config::g_Settings.Home();
        if (!s.From || !s.To || !home)
            return;
        bool arrival = s.To == home, departure = s.From == home;
        if (!arrival && !departure)
            return;
        std::wstring name = Widen(s.Def.Flight);
        double sched = arrival ? s.SchedArr : s.SchedDep;
        double est = arrival ? s.EstArr : s.EstDep;
        int delay = (int)std::lround((est - sched) / 60.0);

        if (!g_EventsArmed)
        {
            // First pass after start: take the current state as the baseline, announce only changes.
            s.AnnouncedDelay = std::max(0, delay);
            return;
        }
        if (was != s.Phase)
        {
            if (s.Phase == Phase::Airborne && was == Phase::Scheduled)
            {
                if (arrival)
                    Emit([&]
                         { return name + Lang::T(L" departed ", L" a décollé de ") + City(s.From) + Lang::T(L"  ·  lands about ", L"  ·  atterrit vers ") +
                                  FormatHHMM(s.EstArr); }, Tone::Info, EventKind::Departed);
                else
                    Emit([&]
                         { return name + Lang::T(L" to ", L" vers ") + City(s.To) + Lang::T(L" has departed", L" a décollé"); }, Tone::Info, EventKind::Departed);
            }
            else if (s.Phase == Phase::Approach && was == Phase::Airborne && arrival)
            {
                Emit([&]
                     { return name + Lang::T(L" from ", L" de ") + City(s.From) + Lang::T(L" is on final approach", L" est en approche finale"); }, Tone::Good, EventKind::Approach);
            }
            else if (s.Phase == Phase::Landed && arrival)
            {
                const FlightState* out = OutboundOf(s);
                Emit([&]
                     {
                std::wstring text = name + Lang::T(L" from ", L" de ") + City(s.From) +
                                    (s.ArrivalEstimated ? Lang::T(L" has arrived", L" est arrivé") : Lang::T(L" has landed", L" a atterri"));
                if (out)
                    text += Lang::T(L"  ·  next departure ", L"  ·  prochain départ ") + Widen(out->Def.Flight) + Lang::T(L" at ", L" à ") +
                            FormatHHMM(out->EstDep);
                return text; }, Tone::Good, EventKind::Landed);
            }
            else if (s.Phase == Phase::Cancelled)
            {
                Emit([&]
                     { return name + (arrival ? Lang::T(L" from ", L" de ") + City(s.From) : Lang::T(L" to ", L" vers ") + City(s.To)) +
                              Lang::T(L" is cancelled", L" est annulé"); }, Tone::Bad, EventKind::Cancelled);
            }
        }
        bool active = s.Phase != Phase::Landed && s.Phase != Phase::Cancelled && !s.NoUpdate && !s.IsAuto;
        if (active && !(departure && s.Phase != Phase::Scheduled))
        {
            if (delay >= 10 && delay - s.AnnouncedDelay >= 10)
            {
                Emit([&]
                     { return name + Lang::T(L" now expected ", L" maintenant prévu à ") + FormatHHMM(est) + L"  ·  " +
                              std::to_wstring(delay) + Lang::T(L" min late", L" min de retard"); }, Tone::Warn, EventKind::Delayed);
                s.AnnouncedDelay = delay;
            }
            else if (s.AnnouncedDelay >= 10 && delay <= Config::g_Settings.OnTimeToleranceMin)
            {
                Emit([&]
                     { return name + Lang::T(L" is back on time", L" est de nouveau à l'heure"); }, Tone::Good, EventKind::OnTime);
                s.AnnouncedDelay = 0;
            }
        }
    }
}
