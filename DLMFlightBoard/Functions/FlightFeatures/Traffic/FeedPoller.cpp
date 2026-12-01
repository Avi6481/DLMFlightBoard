#include "Common.hpp"
#include "Traffic.h"
#include "AdsbJson.h"

#include "FileManager/Settings.h"
#include "Network/Http.h"

namespace Features::Flights::Traffic
{
    static std::vector<std::thread> s_Threads;
    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static Pace s_Pace = Pace::Full;
    static double s_NextCheck = 0;
    static int s_Kick = 0; // bumped by CheckNow

    // Off with no idle interval means paused: it sleeps until a flight wakes it.
    static bool Paused()
    {
        return s_Pace == Pace::Off && Config::g_Settings.FlightawareWeb.AdsbIdleSec <= 0;
    }

    // How long to wait before asking this feed again (under s_Mutex).
    static double IntervalOf(const Config::FeedConfig& cfg)
    {
        const Config::FlightAwareWebConfig& c = Config::g_Settings.FlightawareWeb;
        switch (s_Pace)
        {
        case Pace::Off:
            return c.AdsbIdleSec > 0 ? std::max(cfg.IntervalSec, c.AdsbIdleSec) : 3600.0;
        case Pace::Cruise:
            return std::max(cfg.IntervalSec, c.AdsbCruiseMin * 60);
        case Pace::Fast:
            return std::max(cfg.IntervalSec, c.AdsbFastSec);
        default:
            return cfg.IntervalSec;
        }
    }

    // Seconds until 00:00 UTC, when adsb.lol's daily limit starts again.
    static double UntilUtcMidnight(double now)
    {
        return std::max(60.0, (std::floor(now / 86400.0) + 1) * 86400.0 - now + 60);
    }

    // Trace log: what each check saw of our own flights.
    static void TracePoll(const Config::FeedConfig& cfg, const std::vector<Aircraft>& list)
    {
        const Config::Settings& settings = Config::g_Settings;
        const Config::Airport* home = settings.Home();
        if (!settings.FlightawareWeb.Trace || !home)
            return;
        std::wstring ours;
        for (const Aircraft& a : list)
            for (const std::string& prefix : settings.CallsignPrefixes)
                if (!prefix.empty() && a.Callsign.rfind(prefix, 0) == 0)
                {
                    wchar_t line[200];
                    swprintf_s(line, L"; %S %s %.0f NM from %S, %.0f ft, %.0f kt, track %.0f", a.Callsign.c_str(),
                               a.Airborne() ? L"flying" : L"on ground", a.HasPos ? Geo::DistNm(a.Ll(), {home->Lat, home->Lon}) : -1.0,
                               home->Code.c_str(), a.AltFt, a.Gs, a.Track);
                    ours += line;
                    break;
                }
        Log(L"[trace] ADS-B %s: %zu aircraft%s", cfg.Name.c_str(), list.size(), ours.empty() ? L", none of ours" : ours.c_str());
    }

    static void Run(Config::FeedConfig cfg)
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
                    TracePoll(cfg, list);
                    Ingest(std::move(list), cfg.Name, AppClock::Now());
                    failures = 0;
                }
                else
                {
                    ReportError(cfg.Name, L"bad data: " + Widen(perr));
                    ++failures;
                }
            }
            else if (r.Status == 429)
            {
                // Used up its requests for the day: rest until they reset instead of asking every
                // two minutes. The other feeds carry the board meanwhile.
                double rest = UntilUtcMidnight(AppClock::RealNow());
                ReportError(cfg.Name, L"daily limit reached");
                Log(L"feed '%s' hit its daily limit, resting %.0f min", cfg.Name.c_str(), rest / 60);
                std::unique_lock<std::mutex> lock(s_Mutex);
                if (s_Cv.wait_for(lock, std::chrono::milliseconds(static_cast<long long>(rest * 1000)), []
                                  { return s_Stop; }))
                    return;
                continue;
            }
            else
            {
                ReportError(cfg.Name, r.Error);
                if (failures == 0)
                    Log(L"feed '%s' error: %s", cfg.Name.c_str(), r.Error.c_str());
                ++failures;
            }

            std::unique_lock<std::mutex> lock(s_Mutex);
            // Back off gently while a feed is failing (max 2 min).
            double interval = IntervalOf(cfg);
            double wait = interval * (failures ? std::min(8.0, 1.0 + failures) : 1.0);
            wait = std::min(wait, std::max(interval, 120.0));
            if (s_Pace != Pace::Full)
                wait = interval;
            double remaining = wait - (AppClock::RealNow() - t0);
            s_NextCheck = AppClock::RealNow() + std::max(0.2, remaining);
            Pace pace = s_Pace;
            int kick = s_Kick;
            // A faster pace (a takeoff or landing coming up) or Check now wakes the feed straight away.
            if (s_Cv.wait_for(lock, std::chrono::milliseconds(static_cast<long long>(std::max(0.2, remaining) * 1000)), [pace, kick]
                              { return s_Stop || s_Pace > pace || s_Kick != kick; }))
            {
                if (s_Stop)
                    return;
            }
        }
    }

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = false;
        }
        for (const auto& f : Config::g_Settings.Feeds)
            s_Threads.emplace_back(Run, f);
    }

    const wchar_t* PaceName(Pace pace)
    {
        switch (pace)
        {
        case Pace::Off:
            return L"off";
        case Pace::Cruise:
            return L"cruise";
        case Pace::Fast:
            return L"fast";
        default:
            return L"full";
        }
    }

    void SetPace(Pace pace)
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            if (s_Pace == pace)
                return;
            s_Pace = pace;
        }
        Log(L"ADS-B pace: %s", PaceName(pace));
        s_Cv.notify_all();
    }

    void CheckNow()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            ++s_Kick;
        }
        Log(L"ADS-B: checking now");
        s_Cv.notify_all();
    }

    Pace CurrentPace()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        return s_Pace;
    }

    double NextCheckIn(double now)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        return Paused() ? -1 : std::max(0.0, s_NextCheck - now);
    }

    double StaleAfterSec()
    {
        double minInterval = 1e9;
        for (const auto& f : Config::g_Settings.Feeds)
            minInterval = std::min(minInterval, f.IntervalSec);
        if (minInterval > 1e8)
            minInterval = 10;

        std::lock_guard<std::mutex> lock(s_Mutex);
        if (Paused())
            return 1e9; // paused on purpose, not late
        if (s_Pace == Pace::Full)
            return std::max(60.0, minInterval * 4);
        Config::FeedConfig slowest;
        slowest.IntervalSec = minInterval;
        return IntervalOf(slowest) + 120;
    }

    void Stop()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = true;
        }
        s_Cv.notify_all();
        for (auto& t : s_Threads)
            if (t.joinable())
                t.join();
        s_Threads.clear();
    }

    void FetchOnce()
    {
        double now = AppClock::Now();
        for (const auto& f : Config::g_Settings.Feeds)
        {
            Network::HttpResult r = Network::HttpGet(f.Url, f.Headers);
            std::vector<Aircraft> list;
            std::string perr;
            if (r.Ok && ParseAdsbJson(r.Body, now, list, &perr))
                Ingest(std::move(list), f.Name, now);
            else
                ReportError(f.Name, r.Ok ? Widen(perr) : r.Error);
        }
    }
}
