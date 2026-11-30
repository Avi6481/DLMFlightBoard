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
                    Ingest(std::move(list), cfg.Name, AppClock::Now());
                    failures = 0;
                }
                else
                {
                    ReportError(cfg.Name, L"bad data: " + Widen(perr));
                    ++failures;
                }
            }
            else
            {
                ReportError(cfg.Name, r.Error);
                if (failures == 0)
                    Log(L"feed '%s' error: %s", cfg.Name.c_str(), r.Error.c_str());
                ++failures;
            }
            // Back off gently while a feed is failing (max 2 min).
            double wait = cfg.IntervalSec * (failures ? std::min(8.0, 1.0 + failures) : 1.0);
            wait = std::min(wait, std::max(cfg.IntervalSec, 120.0));
            double remaining = wait - (AppClock::RealNow() - t0);
            std::unique_lock<std::mutex> lock(s_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::milliseconds(static_cast<long long>(std::max(0.2, remaining) * 1000)), []
                              { return s_Stop; }))
                return;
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
