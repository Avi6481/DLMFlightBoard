#include "Core/Extras/Extras.h"

#include <set>

#include "Core/Flights/AeroApi.h"
#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Extras
{
    // ====================================================================== weather alerts

    int WeatherAlert::Severity() const
    {
        if (Colour == "red" || Type == "warning")
            return 3;
        if (Colour == "orange" || Type == "watch")
            return 2;
        if (Colour == "yellow" || Type == "advisory")
            return 1;
        return 0;
    }

    static bool InRing(const std::vector<Geo::LL>& ring, Geo::LL p)
    {
        bool in = false;
        for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
        {
            const Geo::LL &a = ring[i], &b = ring[j];
            if ((a.Lat > p.Lat) != (b.Lat > p.Lat) && p.Lon < (b.Lon - a.Lon) * (p.Lat - a.Lat) / (b.Lat - a.Lat) + a.Lon)
                in = !in;
        }
        return in;
    }

    static void ReadRings(const Json::Value& coords, std::vector<std::vector<Geo::LL>>& out)
    {
        // Polygon: [ring][point][lon,lat]
        for (const auto& ring : coords.Arr)
        {
            std::vector<Geo::LL> r;
            for (const auto& pt : ring.Arr)
                if (pt.Size() >= 2)
                    r.push_back({pt[(size_t)1].Num(), pt[(size_t)0].Num()});
            if (r.size() >= 3)
                out.push_back(std::move(r));
        }
    }

    static std::wstring Sentence(std::string s)
    {
        if (!s.empty())
            s[0] = (char)toupper((unsigned char)s[0]);
        return Widen(s);
    }

    void AlertService::Start(const Config::Settings& s)
    {
        Stop();
        m_Cfg = s;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
        }
        m_Thread = std::thread(&AlertService::Run, this);
    }

    void AlertService::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if (m_Thread.joinable())
            m_Thread.join();
    }

    void AlertService::SetStatic(const std::vector<WeatherAlert>& a)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Data = a;
    }

    std::vector<WeatherAlert> AlertService::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Data;
    }

    bool AlertService::FetchOnce(const Config::Settings& s)
    {
        wchar_t bbox[160];
        swprintf_s(bbox, L"%.2f,%.2f,%.2f,%.2f", s.MapMinLon - 2, s.MapMinLat - 1, s.MapMaxLon + 2, s.MapMaxLat + 1);
        std::wstring url = L"https://api.weather.gc.ca/collections/weather-alerts/items?f=json&limit=300&bbox=" + std::wstring(bbox);
        Network::HttpResult r = Network::HttpGet(url, {}, 30000);
        if (!r.Ok)
        {
            Log(L"weather alerts: %s", r.Error.c_str());
            return false;
        }
        Json::Value root;
        std::string err;
        if (!Json::Parse(r.Body, root, &err))
        {
            Log(L"weather alerts: bad data");
            return false;
        }
        double now = AppClock::Now();
        std::map<std::string, WeatherAlert> byId;
        for (const auto& f : root["features"].Arr)
        {
            const auto& p = f["properties"];
            if (p["status_en"].Str() == "ended")
                continue;
            double expires = Flights::ParseIsoUtc(p["expiration_datetime"].Str());
            if (expires > 0 && expires < now)
                continue;
            WeatherAlert a;
            a.Name = Sentence(p["alert_name_en"].Str());
            a.Area = Widen(p["feature_name_en"].Str());
            a.NameFr = Sentence(p["alert_name_fr"].Str());
            a.AreaFr = Widen(p["feature_name_fr"].Str());
            if (a.NameFr.empty())
                a.NameFr = a.Name;
            if (a.AreaFr.empty())
                a.AreaFr = a.Area;
            a.Type = p["alert_type"].Str();
            a.Colour = p["risk_colour_en"].Str();
            a.Ends = Flights::ParseIsoUtc(p["event_end_datetime"].Str());
            a.Id = p["alert_name_en"].Str() + "|" + p["feature_name_en"].Str();
            const auto& g = f["geometry"];
            if (g["type"].Str() == "Polygon")
                ReadRings(g["coordinates"], a.Rings);
            else if (g["type"].Str() == "MultiPolygon")
                for (const auto& poly : g["coordinates"].Arr)
                    ReadRings(poly, a.Rings);
            WeatherAlert& slot = byId[a.Id];
            if (slot.Id.empty())
                slot = a;
            else
                slot.Rings.insert(slot.Rings.end(), a.Rings.begin(), a.Rings.end());
        }
        std::vector<WeatherAlert> list;
        for (auto& kv : byId)
        {
            WeatherAlert& a = kv.second;
            for (const auto& ap : s.Airports)
            {
                if (!ap.HasCoords)
                    continue;
                for (const auto& ring : a.Rings)
                    if (InRing(ring, ap.Ll()))
                    {
                        a.Airports.push_back(ap.Code);
                        break;
                    }
            }
            list.push_back(std::move(a));
        }
        std::sort(list.begin(), list.end(), [](const WeatherAlert& x, const WeatherAlert& y)
                  { return x.Severity() > y.Severity(); });
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Data = std::move(list);
        return true;
    }

    void AlertService::Run()
    {
        for (;;)
        {
            bool ok = FetchOnce(m_Cfg);
            std::unique_lock<std::mutex> lock(m_Mutex);
            if (m_Cv.wait_for(lock, std::chrono::minutes(ok ? 10 : 3), [this]
                              { return m_Stop; }))
                return;
        }
    }

    // ====================================================================== airline routes

    bool IsAirlineCallsign(const std::string& cs)
    {
        if (cs.size() < 4 || cs.size() > 8)
            return false;
        for (int i = 0; i < 3; ++i)
            if (!isupper((unsigned char)cs[i]))
                return false;
        return isdigit((unsigned char)cs[3]) != 0;
    }

    void RouteService::Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
        }
        m_Thread = std::thread(&RouteService::Run, this);
    }

    void RouteService::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if (m_Thread.joinable())
            m_Thread.join();
    }

    void RouteService::Seed(const std::string& cs, const std::wstring& airline, const std::wstring& route)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Cache[cs] = {true, true, airline, route};
    }

    bool RouteService::Lookup(const std::string& cs, std::wstring& airline, std::wstring& route)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        auto it = m_Cache.find(cs);
        if (it == m_Cache.end())
        {
            if (!IsAirlineCallsign(cs))
                return false;
            m_Cache[cs] = Entry();
            if (m_Queue.size() < 50)
                m_Queue.push_back(cs);
            m_Cv.notify_all();
            return false;
        }
        if (!it->second.Done || !it->second.Found)
            return false;
        airline = it->second.Airline;
        route = it->second.Route;
        return true;
    }

    void RouteService::ResolveNow(const std::string& cs)
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if (m_Cache.count(cs) && m_Cache[cs].Done)
                return;
        }
        if (IsAirlineCallsign(cs))
            Fetch(cs);
    }

    void RouteService::Fetch(const std::string& cs)
    {
        Entry e;
        e.Done = true;
        Network::HttpResult r = Network::HttpGet(L"https://api.adsbdb.com/v0/callsign/" + Widen(cs), {}, 15000);
        if (r.Ok)
        {
            Json::Value root;
            std::string err;
            if (Json::Parse(r.Body, root, &err))
            {
                const auto& fr = root["response"]["flightroute"];
                if (fr.IsObject())
                {
                    std::string o = fr["origin"]["municipality"].Str(), d = fr["destination"]["municipality"].Str();
                    if (!o.empty() && !d.empty())
                    {
                        e.Found = true;
                        e.Airline = Widen(fr["airline"]["name"].Str());
                        e.Route = Widen(o) + L" → " + Widen(d);
                    }
                }
            }
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Cache[cs] = e;
    }

    void RouteService::Run()
    {
        for (;;)
        {
            std::string cs;
            {
                std::unique_lock<std::mutex> lock(m_Mutex);
                m_Cv.wait(lock, [this]
                          { return m_Stop || !m_Queue.empty(); });
                if (m_Stop)
                    return;
                cs = m_Queue.front();
                m_Queue.pop_front();
            }
            Fetch(cs);
            // Be gentle with a free community API.
            std::unique_lock<std::mutex> lock(m_Mutex);
            if (m_Cv.wait_for(lock, std::chrono::milliseconds(1500), [this]
                              { return m_Stop; }))
                return;
        }
    }

    // ====================================================================== northern lights

    void AuroraService::Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
        }
        m_Thread = std::thread(&AuroraService::Run, this);
    }

    void AuroraService::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if (m_Thread.joinable())
            m_Thread.join();
    }

    void AuroraService::SetStatic(const std::vector<KpBin>& b)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Data = b;
    }

    std::vector<KpBin> AuroraService::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Data;
    }

    bool AuroraService::FetchOnce()
    {
        Network::HttpResult r = Network::HttpGet(L"https://services.swpc.noaa.gov/products/noaa-planetary-k-index-forecast.json", {}, 30000);
        if (!r.Ok)
        {
            Log(L"aurora forecast: %s", r.Error.c_str());
            return false;
        }
        Json::Value root;
        if (!Json::Parse(r.Body, root, nullptr) || !root.IsArray())
        {
            Log(L"aurora forecast: bad data");
            return false;
        }
        std::vector<KpBin> bins;
        for (const auto& row : root.Arr)
        {
            KpBin b;
            std::string tag, kind;
            if (row.IsObject())
            { // current format: {"time_tag", "kp", "observed", ...}
                tag = row["time_tag"].Str();
                b.Kp = row["kp"].IsNumber() ? row["kp"].N : atof(row["kp"].Str().c_str());
                kind = row["observed"].Str();
            }
            else if (row.IsArray() && row.Arr.size() >= 3)
            { // older format: header row + arrays
                tag = row.Arr[0].Str();
                b.Kp = atof(row.Arr[1].Str().c_str());
                kind = row.Arr[2].Str();
            }
            b.T = Flights::ParseIsoUtc(tag);
            b.Predicted = kind == "predicted";
            if (b.T > 0)
                bins.push_back(b);
        }
        if (bins.empty())
            return false;
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Data = std::move(bins);
        return true;
    }

    void AuroraService::Run()
    {
        for (;;)
        {
            bool ok = FetchOnce();
            std::unique_lock<std::mutex> lock(m_Mutex);
            if (m_Cv.wait_for(lock, std::chrono::minutes(ok ? 30 : 5), [this]
                              { return m_Stop; }))
                return;
        }
    }

    AuroraOutlook AuroraFor(const std::vector<KpBin>& bins, double now, Geo::LL where, double minKp)
    {
        AuroraOutlook o;
        if (bins.empty())
            return o;
        // The coming dark window: astronomical-ish darkness (sun 12 deg below the horizon).
        auto dark = [&](double t)
        { return Geo::SunElevationDeg(where, t) < -12.0; };
        double start = 0, end = 0;
        const double step = 600;
        for (double t = now; t < now + 24 * 3600; t += step)
        {
            if (dark(t))
            {
                start = t;
                break;
            }
        }
        if (start <= 0 || start - now > 12 * 3600)
            return o;
        for (end = start; end < start + 18 * 3600 && dark(end); end += step)
        {
        }
        for (const auto& b : bins)
        {
            if (b.T + 3 * 3600 <= start || b.T >= end)
                continue; // bin outside the dark hours
            if (b.Kp > o.Kp)
            {
                o.Kp = b.Kp;
                o.Best = std::max(b.T, start);
            }
            if (b.T <= now && now < b.T + 3 * 3600 && dark(now) && b.Kp >= minKp)
                o.Now = true;
        }
        o.Level = o.Kp >= 5 ? 3 : o.Kp >= 4   ? 2
                              : o.Kp >= minKp ? 1
                                              : 0;
        o.ShowBest = !o.Now && o.Level > 0 && o.Best > start + 1800;
        return o;
    }
}
