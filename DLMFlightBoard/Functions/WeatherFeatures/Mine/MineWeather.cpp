#include "Common.hpp"
#include "MineWeather.h"

#include "FileManager/Settings.h"
#include "Network/Http.h"

namespace Features::Weather::Mine
{
    Observation Now;
    Forecast Outlook;

    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static bool s_Kick = false; // CheckNow: ask again without waiting
    static std::thread s_Thread;
    static Observation s_Now;
    static Forecast s_Outlook;

    static const wchar_t* s_Api = L"https://api.weather.gc.ca/collections/";

    // The latest reading of the station, and the area's forecast. Each keeps its last good copy
    // when a fetch fails. True when both came back.
    static bool Fetch()
    {
        const Config::MineWeatherConfig& c = Config::g_Settings.MineWeather;
        bool ok = true;

        Network::HttpResult r = Network::HttpGet(std::wstring(s_Api) + L"swob-realtime/items?f=json&sortby=-date_tm-value&limit=1&stn_id-value=" + Widen(c.Station), {}, 20000);
        Observation obs;
        std::string err;
        if (r.Ok && ParseObservation(r.Body, obs, &err))
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Now = obs;
        }
        else
        {
            Log(L"mine weather: station %S: %s", c.Station.c_str(), r.Ok ? Widen(err).c_str() : r.Error.c_str());
            ok = false;
        }

        r = Network::HttpGet(std::wstring(s_Api) + L"citypageweather-realtime/items/" + Widen(c.Forecast) + L"?f=json", {}, 20000);
        Forecast outlook;
        if (r.Ok && ParseForecast(r.Body, outlook, &err))
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Outlook = outlook;
        }
        else
        {
            Log(L"mine weather: forecast %S: %s", c.Forecast.c_str(), r.Ok ? Widen(err).c_str() : r.Error.c_str());
            ok = false;
        }
        return ok;
    }

    static void Run()
    {
        for (;;)
        {
            bool ok = Fetch();
            std::unique_lock<std::mutex> lock(s_Mutex);
            double wait = ok ? Config::g_Settings.MineWeather.IntervalMin * 60 : 120;
            if (s_Cv.wait_for(lock, std::chrono::milliseconds(static_cast<long long>(wait * 1000)), []
                              { return s_Stop || s_Kick; }) &&
                s_Stop)
                return;
            s_Kick = false;
        }
    }

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = false;
        }
        if (Config::g_Settings.MineWeather.Enabled)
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

    void FetchOnce()
    {
        if (Config::g_Settings.MineWeather.Enabled)
            Fetch();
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
        Now = s_Now;
        Outlook = s_Outlook;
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
