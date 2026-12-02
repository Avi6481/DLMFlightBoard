#include "Common.hpp"
#include "Alerts.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Provider/AeroApi.h"
#include "Network/Http.h"
#include "UI/Panels/Notification/Notification.h"
#include "Utils/Json.h"

namespace Features::Weather
{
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
}

namespace Features::Weather::Alerts
{
    std::vector<WeatherAlert> Active;

    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static bool s_Kick = false; // CheckNow: ask again without waiting
    static std::thread s_Thread;
    static std::vector<WeatherAlert> s_Data;

    static void Run();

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

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = false;
        }
        s_Thread = std::thread(Run);
    }

    void Stop()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = true;
        }
        s_Cv.notify_all();
        if (s_Thread.joinable())
            s_Thread.join();
    }

    bool FetchOnce()
    {
        wchar_t bbox[160];
        swprintf_s(bbox, L"%.2f,%.2f,%.2f,%.2f", Config::g_Settings.MapMinLon - 2, Config::g_Settings.MapMinLat - 1, Config::g_Settings.MapMaxLon + 2, Config::g_Settings.MapMaxLat + 1);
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
            for (const auto& ap : Config::g_Settings.Airports)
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
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Data = std::move(list);
        return true;
    }

    static void Run()
    {
        for (;;)
        {
            bool ok = FetchOnce();
            std::unique_lock<std::mutex> lock(s_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::minutes(ok ? 10 : 3), []
                              { return s_Stop || s_Kick; }) &&
                s_Stop)
                return;
            s_Kick = false;
        }
    }

    void CheckNow()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Kick = true;
        }
        s_Cv.notify_all();
    }

    void Refresh()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        Active = s_Data;
    }

    void Tick(double now)
    {
        static double s_Next = 0;
        static double s_Started = now;
        static bool s_Primed = false;
        static std::set<std::string> s_Seen;

        if (now < s_Next)
            return;

        s_Next = now + 5;
        Refresh();

        // Not the ones already active when the app starts.
        for (const auto& alert : Active)
        {
            if (alert.Airports.empty() || s_Seen.count(alert.Id))
                continue;

            s_Seen.insert(alert.Id);
            if (s_Primed)
                UI::Panels::PushNotification(L"New " + Lang::Lower(alert.Name) + L"  ·  " + alert.Area, alert.NameFr + L"  ·  " + alert.AreaFr,
                                             alert.Severity() >= 3 ? Tone::Bad : Tone::Warn, EventKind::Weather, now);
        }

        if (!Active.empty() || now > s_Started + 90)
            s_Primed = true;
    }

    std::vector<WeatherAlert> Relevant()
    {
        std::vector<WeatherAlert> relevant;
        for (const auto& alert : Active)
            if (!alert.Airports.empty())
                relevant.push_back(alert);

        return relevant;
    }

    Tone ToneOf(const WeatherAlert& alert)
    {
        if (alert.Colour == "red")
            return Tone::Bad;

        if (alert.Colour == "orange")
            return Tone::Severe;

        if (alert.Colour == "yellow")
            return Tone::Warn;

        return Tone::Info;
    }

    std::wstring NameOf(const WeatherAlert& alert)
    {
        return Lang::Fr() ? alert.NameFr : alert.Name;
    }

    std::wstring AreaOf(const WeatherAlert& alert)
    {
        return Lang::Fr() ? alert.AreaFr : alert.Area;
    }
}
