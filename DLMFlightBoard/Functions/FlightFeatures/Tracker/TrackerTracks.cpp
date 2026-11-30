#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    // Keeps the path of every flight in or out of home for today's map layer. A point every
    // nautical mile is plenty at map scale and keeps a long day to a few thousand points.
    void RecordTrack(const FlightState& s, Geo::LL p, bool ground, double now)
    {
        const Config::Airport* home = Config::g_Settings.Home();
        if (!home || ground || !s.From || !s.To || (s.From != home && s.To != home))
            return;
        int day = LocalDateOf(now).Key();
        if (day != g_TrackDay)
        {
            g_DayTracks.clear();
            g_TrackDay = day;
        }
        TrackLog& t = g_DayTracks[s.Key];
        if (t.Pts.empty())
        {
            t.From = s.From->Code;
            t.To = s.To->Code;
        }
        if (t.Pts.size() >= 1500 || (!t.Pts.empty() && Geo::DistNm(t.Pts.back(), p) < 1.0))
            return;
        t.Pts.push_back(p);
        if (g_OnTrackPoint)
            g_OnTrackPoint(s.Key, t, p);
    }

    void BuildTracks(double now, ViewModel& vm)
    {
        vm.Tracks.clear();
        if (g_TrackDay != LocalDateOf(now).Key())
            return; // yesterday's paths are gone at midnight
        for (const auto& kv : g_DayTracks)
        {
            const TrackLog& t = kv.second;
            if (t.Pts.empty())
                continue;
            DayTrack d;
            d.Key = kv.first;
            d.Pts = t.Pts;
            const Config::Airport* from = Config::g_Settings.FindAirport(t.From);
            const Config::Airport* to = Config::g_Settings.FindAirport(t.To);
            auto it = g_States.find(kv.first);
            const FlightState* s = it == g_States.end() ? nullptr : &it->second;
            // Read back from the log with no flight behind it: only keep paths that really reached
            // or left the mine (not a leg that turned out to land somewhere else).
            if (!s && Config::g_Settings.Home())
            {
                Geo::LL h = Config::g_Settings.Home()->Ll();
                if (std::min(Geo::DistNm(t.Pts.front(), h), Geo::DistNm(t.Pts.back(), h)) > 45)
                    continue;
            }
            // Radar coverage ends well before the strip, so the first / last miles are drawn as a
            // dotted stretch: we know the aircraft flew it, we just didn't see it.
            if (from && from->HasCoords && Geo::DistNm(from->Ll(), t.Pts.front()) > 2.0)
            {
                d.HasStart = true;
                d.Start = from->Ll();
            }
            if (s && s->Phase == Phase::Landed && to && to->HasCoords && Geo::DistNm(t.Pts.back(), to->Ll()) > 2.0)
            {
                d.HasEnd = true;
                d.End = to->Ll();
            }
            if (d.Pts.size() + (d.HasStart ? 1 : 0) + (d.HasEnd ? 1 : 0) < 2)
                continue;
            vm.Tracks.push_back(std::move(d));
        }
    }
}
