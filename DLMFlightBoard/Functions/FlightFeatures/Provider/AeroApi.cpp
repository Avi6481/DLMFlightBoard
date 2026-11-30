#include "Common.hpp"
#include "AeroApi.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Network/Http.h"

namespace Features::Flights::AeroApi
{
    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static std::thread s_Thread;
    static std::vector<ProviderFlight> s_Data;
    static uint64_t s_Version = 0;
    static AeroApiHealth s_Health;
    static int s_UsageDay = 0;
    static double s_LastCall = 0;

    static void Run();

    static std::string IsoUtc(double epoch)
    {
        time_t t = (time_t)epoch;
        tm g{};
        gmtime_s(&g, &t);
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &g);
        return buf;
    }

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = false;
            s_Health.Enabled = Config::g_Settings.Aeroapi.Enabled;
            s_Health.Budget = Config::g_Settings.Aeroapi.MaxCallsPerDay;
        }
        if (!Config::g_Settings.Aeroapi.Enabled)
            return;
        // Remember today's call count across restarts so the daily budget holds.
        std::string text;
        if (ReadFileUtf8(ExeDir() + L"logs\\aeroapi-usage.txt", text))
        {
            int day = 0, count = 0;
            double last = 0;
            if (sscanf_s(text.c_str(), "%d %d %lf", &day, &count, &last) >= 2 && day == LocalDateOf(AppClock::RealNow()).Key())
            {
                s_UsageDay = day;
                s_Health.CallsToday = count;
                s_LastCall = last;
            }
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

    bool LoadFile(const std::wstring& path, std::wstring& err)
    {
        std::string body;
        if (!ReadFileUtf8(path, body))
        {
            err = L"cannot read " + path;
            return false;
        }
        std::vector<ProviderFlight> list;
        std::string perr;
        if (!ParseAeroApiFlights(body, list, &perr))
        {
            err = Widen(perr);
            return false;
        }
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Data = std::move(list);
        ++s_Version;
        s_Health.Enabled = true;
        s_Health.LastOk = AppClock::Now();
        return true;
    }

    bool Take(uint64_t& version, std::vector<ProviderFlight>& out)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (s_Version == version)
            return false;
        version = s_Version;
        out = s_Data;
        return true;
    }

    AeroApiHealth Health()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        return s_Health;
    }

    static void SaveUsage()
    {
        std::wstring dir = ExeDir() + L"logs";
        CreateDirectoryW(dir.c_str(), nullptr);
        FILE* f = nullptr;
        if (_wfopen_s(&f, (dir + L"\\aeroapi-usage.txt").c_str(), L"w") == 0 && f)
        {
            fprintf(f, "%d %d %.0f\n", s_UsageDay, s_Health.CallsToday, s_LastCall);
            fclose(f);
        }
    }

    static bool FetchOnce()
    {
        double now = AppClock::RealNow();
        std::wstring url = L"https://aeroapi.flightaware.com/aeroapi/airports/" + Widen(Config::g_Settings.HomeCode) +
                           L"/flights?start=" + Widen(IsoUtc(now - 8 * 3600)) + L"&end=" + Widen(IsoUtc(now + 20 * 3600));
        Network::HttpResult r = Network::HttpGet(url, {{L"x-apikey", Config::g_Settings.Aeroapi.ApiKey}}, 20000);
        std::vector<ProviderFlight> list;
        std::string perr;
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (!r.Ok)
        {
            s_Health.Error = r.Status == 401 || r.Status == 403 ? L"AeroAPI key rejected" : L"AeroAPI " + r.Error;
            Log(L"%s", s_Health.Error.c_str());
            return false;
        }
        if (!ParseAeroApiFlights(r.Body, list, &perr))
        {
            s_Health.Error = L"AeroAPI bad data: " + Widen(perr);
            return false;
        }
        s_Data = std::move(list);
        ++s_Version;
        s_Health.LastOk = now;
        s_Health.Error.clear();
        Log(L"AeroAPI: %zu flights for %S (call %d of %d today)", s_Data.size(), Config::g_Settings.HomeCode.c_str(), s_Health.CallsToday,
            s_Health.Budget);
        return true;
    }

    static void Run()
    {
        const Config::AeroApiConfig& c = Config::g_Settings.Aeroapi;
        double interval = (c.ActiveEndMin - c.ActiveStartMin) * 60.0 / std::max(1, c.MaxCallsPerDay);
        for (;;)
        {
            double now = AppClock::RealNow();
            LocalDate d = LocalDateOf(now);
            int minutes = (int)((now - LocalEpoch(d, 0)) / 60.0);
            bool callNow = false;
            {
                std::lock_guard<std::mutex> lock(s_Mutex);
                if (s_UsageDay != d.Key())
                {
                    s_UsageDay = d.Key();
                    s_Health.CallsToday = 0;
                }
                bool active = minutes >= c.ActiveStartMin && minutes < c.ActiveEndMin;
                if (active && s_Health.CallsToday < c.MaxCallsPerDay && now - s_LastCall >= interval - 1)
                {
                    callNow = true;
                    ++s_Health.CallsToday;
                    s_LastCall = now;
                }
            }
            if (callNow)
            {
                FetchOnce();
                std::lock_guard<std::mutex> lock(s_Mutex);
                SaveUsage();
            }
            std::unique_lock<std::mutex> lock(s_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::seconds(30), []
                              { return s_Stop; }))
                return;
        }
    }

    void Tick()
    {
        static uint64_t s_Seen = 0;

        std::vector<ProviderFlight> flights;
        if (Take(s_Seen, flights))
            Tracker::SetProviderFlights(std::move(flights));
    }
}
