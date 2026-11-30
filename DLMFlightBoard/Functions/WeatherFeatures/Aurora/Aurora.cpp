#include "Common.hpp"
#include "Aurora.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Provider/AeroApi.h"
#include "Network/Http.h"
#include "Utils/Json.h"

namespace Features::Weather::Aurora
{
    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static std::thread s_Thread;
    static std::vector<KpBin> s_Data;
    static std::vector<KpBin> s_Bins; // main thread copy

    static void Run();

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
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Data = std::move(bins);
        return true;
    }

    static void Run()
    {
        for (;;)
        {
            bool ok = FetchOnce();
            std::unique_lock<std::mutex> lock(s_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::minutes(ok ? 30 : 5), []
                              { return s_Stop; }))
                return;
        }
    }

    AuroraOutlook For(const std::vector<KpBin>& bins, double now, Geo::LL where, double minKp)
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

    void Refresh()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Bins = s_Data;
    }

    void Tick(double now)
    {
        static double s_Next = 0;

        if (now < s_Next)
            return;

        Refresh();
        s_Next = now + 60;
    }

    AuroraOutlook Current(double now)
    {
        const Config::Airport* home = Config::g_Settings.Home();
        if (!Config::g_Settings.Aurora || !home)
            return {};

        return For(s_Bins, now, home->Ll(), Config::g_Settings.AuroraMinKp);
    }

    std::wstring Text(const AuroraOutlook& outlook)
    {
        static const wchar_t* s_NowEn[] = {L"", L"Possible now, low in the north", L"Good chance right now", L"Likely overhead right now"};
        static const wchar_t* s_NowFr[] = {L"", L"Possibles maintenant, bas au nord", L"Bonnes chances en ce moment", L"Probables au-dessus de nous"};
        static const wchar_t* s_TonightEn[] = {L"", L"Possible tonight, low in the north", L"Good chance tonight", L"Likely overhead tonight"};
        static const wchar_t* s_TonightFr[] = {L"", L"Possibles ce soir, bas au nord", L"Bonnes chances ce soir", L"Probables au-dessus de nous ce soir"};

        int level = std::clamp(outlook.Level, 0, 3);
        std::wstring text = outlook.Now ? Lang::T(s_NowEn[level], s_NowFr[level]) : Lang::T(s_TonightEn[level], s_TonightFr[level]);
        text += L"  ·  Kp " + std::to_wstring(static_cast<int>(std::lround(outlook.Kp)));
        if (outlook.ShowBest)
            text += Lang::T(L"  ·  best around ", L"  ·  surtout vers ") + FormatHHMM(outlook.Best);

        return text;
    }
}
