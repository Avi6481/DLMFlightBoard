#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

#include "FileManager/Settings.h"

namespace Features::Flights::Tracker
{
    bool Lost(double posTime, double now, bool flightAware)
    {
        // FlightAware's track points are 20-60 s old by the time its page is read.
        const double grace = 120;
        if (now - posTime <= grace)
            return false;
        if (flightAware)
        {
            // Its page is read every adsbFastSec around takeoff and landing, every adsbCruiseMin in
            // between: lost once a newer point should have come by now.
            const Config::FlightAwareWebConfig& c = Config::g_Settings.FlightawareWeb;
            bool fast = Traffic::CurrentPace() >= Traffic::Pace::Fast;
            return now - posTime > (fast ? c.AdsbFastSec : c.AdsbCruiseMin * 60) + grace;
        }
        // ADS-B: when a feed last answered. A check after this fix that didn't have it = lost.
        double heard = Traffic::Health().LastOk;
        return heard <= 0 || heard - posTime > grace;
    }

    static std::wstring Describe(const FlightState& s, const wchar_t* what, double at)
    {
        return Widen(s.Def.Flight) + L" " + Widen(s.From->Code) + L"->" + Widen(s.To->Code) + L" " + what + L" (" + FormatHHMM(at) + L")";
    }

    Traffic::Pace AdsbPace(double now, const std::vector<Aircraft>& traffic, std::wstring& why)
    {
        const Config::Settings& settings = Config::g_Settings;
        const Config::FlightAwareWebConfig& c = settings.FlightawareWeb;
        const Config::Airport* home = settings.Home();

        Traffic::Pace pace = Traffic::Pace::Off;
        why = L"nothing about to leave or in the air";
        auto raise = [&](Traffic::Pace p, const std::wstring& text)
        {
            if (p > pace)
            {
                pace = p;
                why = text;
            }
        };

        std::unordered_set<std::string> tracked;
        for (const auto& kv : g_States)
        {
            const FlightState& s = kv.second;
            if (!s.Hex.empty())
                tracked.insert(s.Hex);
            if (!home || !s.From || !s.To || (s.From != home && s.To != home))
                continue;

            if (s.Phase == Phase::Scheduled)
            {
                // From 5 min before its departure time until it is seen leaving (2 h at most).
                double departure = s.EstDep > 0 ? s.EstDep : s.SchedDep;
                if (departure > 0 && now >= departure - 5 * 60 && now < departure + 2 * 3600)
                    raise(Traffic::Pace::Fast, Describe(s, L"waiting for takeoff", departure));
            }
            else if (s.Phase == Phase::Airborne || s.Phase == Phase::Approach)
            {
                double arrival = s.EstArr > 0 ? s.EstArr : s.Eta;
                if (s.ActualDep > 0 && now < s.ActualDep + c.AdsbTakeoffMin * 60)
                    raise(Traffic::Pace::Fast, Describe(s, L"taking off", s.ActualDep));
                else if (s.To == home && arrival > 0 && now >= arrival - c.AdsbLandingMin * 60)
                    raise(Traffic::Pace::Fast, Describe(s, L"landing", arrival));
                else if (s.SignalLost || !s.HasFix)
                    // Out of coverage (or never seen): look every minute so it is picked up again
                    // as soon as a receiver hears it, instead of up to a cruise check later.
                    raise(Traffic::Pace::Fast, Describe(s, s.HasFix ? L"lost, looking for it, ETA" : L"not seen yet, ETA", arrival));
                else
                    raise(Traffic::Pace::Cruise, Describe(s, L"cruising, ETA", arrival));
            }
        }

        // One of our flights near the mine that FlightAware didn't list.
        if (home && pace < Traffic::Pace::Fast)
            for (const Aircraft& a : traffic)
            {
                if (tracked.count(a.Hex) || !a.HasPos || !a.Airborne() || Geo::DistNm(a.Ll(), home->Ll()) > 100)
                    continue;
                for (const std::string& prefix : settings.CallsignPrefixes)
                    if (!prefix.empty() && a.Callsign.rfind(prefix, 0) == 0)
                        raise(Traffic::Pace::Fast, Widen(a.Callsign) + L" flying near the mine, not listed");
            }
        return pace;
    }
}
