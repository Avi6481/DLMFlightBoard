#include "Common.hpp"
#include "Traffic.h"

#include "FileManager/Settings.h"

namespace Features::Flights::Traffic
{
    std::vector<Aircraft> Live;

    static std::mutex s_Mutex;
    static std::unordered_map<std::string, Aircraft> s_Map;
    static FeedHealth s_Health;

    void Ingest(std::vector<Aircraft>&& batch, const std::wstring& source, double now)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        for (auto& in : batch)
        {
            auto it = s_Map.find(in.Hex);
            if (it == s_Map.end())
            {
                if (in.HasPos)
                    in.Trail.push_back({in.Lat, in.Lon, in.PosTime, in.AltFt});
                s_Map.emplace(in.Hex, std::move(in));
                continue;
            }
            Aircraft& a = it->second;
            // Keep the freshest data when several feeds report the same aircraft.
            if (in.HasPos && in.PosTime + 0.5 < a.PosTime)
                continue;
            if (!in.Callsign.empty())
                a.Callsign = in.Callsign;
            if (!in.Reg.empty())
                a.Reg = in.Reg;
            if (!in.Type.empty())
                a.Type = in.Type;
            a.LastSeen = std::max(a.LastSeen, in.LastSeen);
            if (in.HasAlt)
            {
                a.AltFt = in.AltFt;
                a.HasAlt = true;
            }
            a.OnGround = in.OnGround;
            if (in.HasGs)
            {
                a.Gs = in.Gs;
                a.HasGs = true;
            }
            if (in.HasTrack)
            {
                a.Track = in.Track;
                a.HasTrack = true;
            }
            a.VsFpm = in.VsFpm;
            if (in.HasPos)
            {
                a.Lat = in.Lat;
                a.Lon = in.Lon;
                a.PosTime = in.PosTime;
                a.HasPos = true;
                const TrailPoint* last = a.Trail.empty() ? nullptr : &a.Trail.back();
                if (!last || in.PosTime - last->T >= 8 || Geo::DistNm({last->Lat, last->Lon}, in.Ll()) > 1.5)
                    a.Trail.push_back({in.Lat, in.Lon, in.PosTime, in.AltFt});
                // Keep ~40 minutes of history.
                size_t drop = 0;
                while (drop < a.Trail.size() && now - a.Trail[drop].T > 2400)
                    ++drop;
                if (a.Trail.size() - drop > 400)
                    drop = a.Trail.size() - 400;
                if (drop)
                    a.Trail.erase(a.Trail.begin(), a.Trail.begin() + (ptrdiff_t)drop);
            }
        }
        s_Health.LastOk = now;
        s_Health.Source = source;
        s_Health.Error.clear();
        s_Health.Count = (int)batch.size();
    }

    void ReportError(const std::wstring& source, const std::wstring& err)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Health.Error = source + L": " + err;
    }

    void SetDemo(bool d)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Health.Demo = d;
    }

    std::vector<Aircraft> Snapshot()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        std::vector<Aircraft> out;
        out.reserve(s_Map.size());
        for (const auto& kv : s_Map)
            out.push_back(kv.second);
        return out;
    }

    FeedHealth Health()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        return s_Health;
    }

    void Prune(double now, double maxAgeSec)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        for (auto it = s_Map.begin(); it != s_Map.end();)
        {
            if (now - it->second.LastSeen > maxAgeSec)
                it = s_Map.erase(it);
            else
                ++it;
        }
    }

    void Refresh()
    {
        Live = Snapshot();
    }

    void Tick(double now)
    {
        static double s_NextPrune = 0;
        static double s_NextSnapshot = 0;

        if (now >= s_NextPrune)
        {
            Prune(now);
            s_NextPrune = now + 30;
        }

        if (now >= s_NextSnapshot)
        {
            Refresh();
            s_NextSnapshot = now + 0.5;
        }
    }

    double StaleAfterSec()
    {
        double minInterval = 1e9;
        for (const auto& f : Config::g_Settings.Feeds)
            minInterval = std::min(minInterval, f.IntervalSec);

        return std::max(60.0, (minInterval < 1e8 ? minInterval : 10) * 4);
    }

    bool Healthy(double now)
    {
        FeedHealth h = Health();
        if (h.Demo)
            return true;

        return h.LastOk > 0 && now - h.LastOk < StaleAfterSec();
    }
}
