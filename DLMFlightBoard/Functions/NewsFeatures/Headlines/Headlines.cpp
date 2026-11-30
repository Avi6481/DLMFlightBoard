#include "Common.hpp"
#include "Headlines.h"

#include "FileManager/Settings.h"
#include "Network/Http.h"

namespace Features::News::Headlines
{
    NewsSnapshot Latest;

    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static std::thread s_Thread;
    static NewsSnapshot s_Data;

    bool FetchOnce()
    {
        const Config::Settings& settings = Config::g_Settings;
        if (!settings.TickerEnabled || !settings.TickerNews)
            return false;
        bool any = false;
        for (int l = 0; l < 2; ++l)
        {
            if (settings.NewsUrl[l].empty())
                continue;
            Network::HttpResult r = Network::HttpGet(settings.NewsUrl[l], {{L"User-Agent", L"DLMFlightBoard/1.0"}}, 30000);
            if (!r.Ok)
            {
                Log(L"news (%s): %s", l ? L"fr" : L"en", r.Error.c_str());
                continue;
            }
            auto titles = RssTitles(r.Body, 12);
            if (titles.empty())
                continue;
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Data.Headlines[l] = std::move(titles);
            s_Data.Updated = AppClock::RealNow();
            any = true;
        }
        return any;
    }

    static void Run()
    {
        for (;;)
        {
            bool ok = FetchOnce();
            std::unique_lock<std::mutex> lock(s_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::minutes(ok ? 15 : 5), []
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
        if (!Config::g_Settings.TickerEnabled || !Config::g_Settings.TickerNews)
            return;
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

    void Refresh()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        Latest = s_Data;
    }

    void Tick(double now)
    {
        static double s_Next = 0;

        if (now < s_Next)
            return;

        Refresh();
        s_Next = now + 5;
    }
}
