#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

#include "FileManager/Settings.h"

namespace Features::Flights::Tracker
{
    static const wchar_t* PhaseName(Phase phase)
    {
        switch (phase)
        {
        case Phase::Scheduled:
            return L"on the ground";
        case Phase::Airborne:
            return L"in the air";
        case Phase::Approach:
            return L"on approach";
        case Phase::Landed:
            return L"landed";
        case Phase::Cancelled:
            return L"cancelled";
        }
        return L"?";
    }

    static std::wstring Clock(double epoch)
    {
        return epoch > 0 ? FormatHHMM(epoch) : L"--:--";
    }

    // Trace log: a line for every flight of today whenever its phase changes, and once a minute
    // while it is in the air, with what the board works out from ADS-B.
    void Trace(double now)
    {
        static std::map<std::string, Phase> s_Phase;
        static double s_Next = 0;

        if (!Config::g_Settings.FlightawareWeb.Trace)
            return;
        bool minute = now >= s_Next;
        if (minute)
            s_Next = now + 60;

        const Config::Airport* home = Config::g_Settings.Home();
        for (const auto& kv : g_States)
        {
            const FlightState& s = kv.second;
            if (!s.From || !s.To || std::abs(s.SchedDep - now) > 12 * 3600)
                continue;

            auto seen = s_Phase.find(kv.first);
            bool changed = seen == s_Phase.end() || seen->second != s.Phase;
            bool flying = s.Phase == Phase::Airborne || s.Phase == Phase::Approach;
            if (!changed && !(minute && flying))
                continue;
            s_Phase[kv.first] = s.Phase;

            wchar_t position[160] = L"no position";
            if (s.HasFix && home)
                swprintf_s(position, L"%.0f NM from %S, %.0f ft, %.0f kt, seen %.0f s ago", Geo::DistNm(s.LastPos, {home->Lat, home->Lon}),
                           home->Code.c_str(), s.LastAlt, s.LastGs, now - s.LastPosTime);
            Log(L"[trace] tracker %S %S->%S: %s%s | dep sched %s est %s act %s | arr sched %s est %s act %s eta %s | %s%s%s",
                s.Def.Flight.c_str(), s.From->Code.c_str(), s.To->Code.c_str(), PhaseName(s.Phase), changed ? L" (changed)" : L"",
                Clock(s.SchedDep).c_str(), Clock(s.EstDep).c_str(), Clock(s.ActualDep).c_str(), Clock(s.SchedArr).c_str(),
                Clock(s.EstArr).c_str(), Clock(s.ActualArr).c_str(), Clock(s.Eta).c_str(), position,
                s.Hex.empty() ? L"" : (L", aircraft " + Widen(s.Hex)).c_str(), s.SignalLost ? L", signal lost" : L"");
        }
    }

    std::vector<std::wstring> DebugLines(double now)
    {
        std::vector<std::wstring> lines;
        const Config::Airport* home = Config::g_Settings.Home();
        for (const auto& kv : g_States)
        {
            const FlightState& s = kv.second;
            if (!s.From || !s.To || std::abs(s.SchedDep - now) > 12 * 3600)
                continue;
            wchar_t line[400];
            swprintf_s(line, L"%S %S->%S  %s  |  dep %s (act %s)  |  arr %s (act %s)", s.Def.Flight.c_str(), s.From->Code.c_str(),
                       s.To->Code.c_str(), PhaseName(s.Phase), Clock(s.EstDep > 0 ? s.EstDep : s.SchedDep).c_str(), Clock(s.ActualDep).c_str(),
                       Clock(s.EstArr > 0 ? s.EstArr : s.SchedArr).c_str(), Clock(s.ActualArr).c_str());
            std::wstring text = line;
            if (s.HasFix && home && (s.Phase == Phase::Airborne || s.Phase == Phase::Approach))
            {
                swprintf_s(line, L"  |  %.0f NM, %.0f ft, %.0f kt, fix %.0f s ago from %s%s", Geo::DistNm(s.LastPos, home->Ll()), s.LastAlt,
                           s.LastGs, now - s.LastPosTime, s.FromFlightAware ? L"FlightAware" : L"ADS-B", s.SignalLost ? L", LOST" : L"");
                text += line;
            }
            lines.push_back(text);
        }
        return lines;
    }
}
