#include "Core/Flights/Traffic.h"

#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Flights
{
    Geo::LL PredictPosition(const Aircraft& a, double now, double maxSec)
    {
        if (!a.HasPos)
            return {a.Lat, a.Lon};
        if (a.OnGround || !a.HasTrack || !a.HasGs || a.Gs < 40)
            return {a.Lat, a.Lon};
        double dt = std::clamp(now - a.PosTime, 0.0, maxSec);
        return Geo::Destination({a.Lat, a.Lon}, a.Track, a.Gs * dt / 3600.0);
    }

    std::string NormalizeReg(const std::string& r)
    {
        std::string out;
        for (char c : r)
            if (c != '-' && c != ' ')
                out += (char)toupper((unsigned char)c);
        return out;
    }

    // ------------------------------------------------------------------ store

    void TrafficStore::Ingest(std::vector<Aircraft>&& batch, const std::wstring& source, double now)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto& in : batch)
        {
            auto it = m_Map.find(in.Hex);
            if (it == m_Map.end())
            {
                if (in.HasPos)
                    in.Trail.push_back({in.Lat, in.Lon, in.PosTime, in.AltFt});
                m_Map.emplace(in.Hex, std::move(in));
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
        m_Health.LastOk = now;
        m_Health.Source = source;
        m_Health.Error.clear();
        m_Health.Count = (int)batch.size();
    }

    void TrafficStore::ReportError(const std::wstring& source, const std::wstring& err)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Health.Error = source + L": " + err;
    }

    void TrafficStore::SetDemo(bool d)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Health.Demo = d;
    }

    std::vector<Aircraft> TrafficStore::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        std::vector<Aircraft> out;
        out.reserve(m_Map.size());
        for (const auto& kv : m_Map)
            out.push_back(kv.second);
        return out;
    }

    FeedHealth TrafficStore::Health() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Health;
    }

    void TrafficStore::Prune(double now, double maxAgeSec)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for (auto it = m_Map.begin(); it != m_Map.end();)
        {
            if (now - it->second.LastSeen > maxAgeSec)
                it = m_Map.erase(it);
            else
                ++it;
        }
    }

    // ------------------------------------------------------------------ parsing

    bool ParseAdsbJson(const std::string& body, double now, std::vector<Aircraft>& out, std::string* err)
    {
        Json::Value root;
        if (!Json::Parse(body, root, err))
            return false;
        // ADSBx v2 / adsb.lol use "ac"; a local readsb/dump1090 aircraft.json uses "aircraft".
        const Json::Value* list = &root["ac"];
        if (!list->IsArray())
            list = &root["aircraft"];
        if (!list->IsArray())
        {
            if (err)
                *err = "no 'ac' or 'aircraft' array in response";
            return false;
        }
        out.clear();
        out.reserve(list->Arr.size());
        for (const auto& v : list->Arr)
        {
            Aircraft a;
            a.Hex = v["hex"].Str();
            if (a.Hex.empty())
                continue;
            for (auto& c : a.Hex)
                c = (char)tolower((unsigned char)c);
            if (a.Hex[0] == '~')
                continue; // TIS-B/anonymous tracks without a stable address
            a.Callsign = ToUpperAscii(Trim(v["flight"].Str()));
            a.Reg = ToUpperAscii(Trim(v["r"].Str()));
            a.Type = ToUpperAscii(Trim(v["t"].Str()));
            double seen = v["seen"].Num(0);
            a.LastSeen = now - seen;

            const auto& alt = v["alt_baro"];
            if (alt.IsString() && alt.S == "ground")
            {
                a.OnGround = true;
                a.HasAlt = false;
            }
            else if (alt.IsNumber())
            {
                a.AltFt = alt.N;
                a.HasAlt = true;
            }
            else if (v["alt_geom"].IsNumber())
            {
                a.AltFt = v["alt_geom"].N;
                a.HasAlt = true;
            }
            if (v["gs"].IsNumber())
            {
                a.Gs = v["gs"].N;
                a.HasGs = true;
            }
            if (v["track"].IsNumber())
            {
                a.Track = v["track"].N;
                a.HasTrack = true;
            }
            else if (v["true_heading"].IsNumber())
            {
                a.Track = v["true_heading"].N;
                a.HasTrack = true;
            }
            a.VsFpm = v["baro_rate"].Num(v["geom_rate"].Num(0));

            if (v["lat"].IsNumber() && v["lon"].IsNumber())
            {
                a.Lat = v["lat"].N;
                a.Lon = v["lon"].N;
                a.HasPos = true;
                a.PosTime = now - v["seen_pos"].Num(seen);
            }
            else if (v["lastPosition"].IsObject())
            {
                const auto& lp = v["lastPosition"];
                a.Lat = lp["lat"].Num();
                a.Lon = lp["lon"].Num();
                a.HasPos = lp["lat"].IsNumber();
                a.PosTime = now - lp["seen_pos"].Num(60);
            }
            out.push_back(std::move(a));
        }
        return true;
    }

    // ------------------------------------------------------------------ poller

    void FeedPoller::Start(const std::vector<Config::FeedConfig>& feeds, TrafficStore* store)
    {
        Stop();
        m_Store = store;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
        }
        for (const auto& f : feeds)
            m_Threads.emplace_back(&FeedPoller::Run, this, f);
    }

    void FeedPoller::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        for (auto& t : m_Threads)
            if (t.joinable())
                t.join();
        m_Threads.clear();
    }

    void FeedPoller::Run(Config::FeedConfig cfg)
    {
        Log(L"feed '%s' polling %s every %.0f s", cfg.Name.c_str(), cfg.Url.c_str(), cfg.IntervalSec);
        int failures = 0;
        for (;;)
        {
            double t0 = AppClock::RealNow();
            Network::HttpResult r = Network::HttpGet(cfg.Url, cfg.Headers, 15000);
            if (r.Ok)
            {
                std::vector<Aircraft> list;
                std::string perr;
                if (ParseAdsbJson(r.Body, AppClock::Now(), list, &perr))
                {
                    m_Store->Ingest(std::move(list), cfg.Name, AppClock::Now());
                    failures = 0;
                }
                else
                {
                    m_Store->ReportError(cfg.Name, L"bad data: " + Widen(perr));
                    ++failures;
                }
            }
            else
            {
                m_Store->ReportError(cfg.Name, r.Error);
                if (failures == 0)
                    Log(L"feed '%s' error: %s", cfg.Name.c_str(), r.Error.c_str());
                ++failures;
            }
            // Back off gently while a feed is failing (max 2 min).
            double wait = cfg.IntervalSec * (failures ? std::min(8.0, 1.0 + failures) : 1.0);
            wait = std::min(wait, std::max(cfg.IntervalSec, 120.0));
            double remaining = wait - (AppClock::RealNow() - t0);
            std::unique_lock<std::mutex> lock(m_Mutex);
            if (m_Cv.wait_for(lock, std::chrono::milliseconds((long long)(std::max(0.2, remaining) * 1000)),
                              [this]
                              { return m_Stop; }))
                return;
        }
    }
}
