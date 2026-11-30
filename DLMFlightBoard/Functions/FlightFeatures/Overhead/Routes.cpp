#include "Common.hpp"
#include "Routes.h"

#include "Network/Http.h"
#include "Utils/Json.h"

namespace Features::Flights::Routes
{
    struct Entry
    {
        bool Done = false, Found = false;
        std::wstring Airline, Route;
    };

    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static std::thread s_Thread;
    static std::map<std::string, Entry> s_Cache;
    static std::deque<std::string> s_Queue;

    static void Run();
    static void Fetch(const std::string& cs);

    bool IsAirlineCallsign(const std::string& cs)
    {
        if (cs.size() < 4 || cs.size() > 8)
            return false;
        for (int i = 0; i < 3; ++i)
            if (!isupper((unsigned char)cs[i]))
                return false;
        return isdigit((unsigned char)cs[3]) != 0;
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

    void Seed(const std::string& cs, const std::wstring& airline, const std::wstring& route)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Cache[cs] = {true, true, airline, route};
    }

    bool Lookup(const std::string& cs, std::wstring& airline, std::wstring& route)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        auto it = s_Cache.find(cs);
        if (it == s_Cache.end())
        {
            if (!IsAirlineCallsign(cs))
                return false;
            s_Cache[cs] = Entry();
            if (s_Queue.size() < 50)
                s_Queue.push_back(cs);
            s_Cv.notify_all();
            return false;
        }
        if (!it->second.Done || !it->second.Found)
            return false;
        airline = it->second.Airline;
        route = it->second.Route;
        return true;
    }

    void ResolveNow(const std::string& cs)
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            if (s_Cache.count(cs) && s_Cache[cs].Done)
                return;
        }
        if (IsAirlineCallsign(cs))
            Fetch(cs);
    }

    static void Fetch(const std::string& cs)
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
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Cache[cs] = e;
    }

    static void Run()
    {
        for (;;)
        {
            std::string cs;
            {
                std::unique_lock<std::mutex> lock(s_Mutex);
                s_Cv.wait(lock, []
                          { return s_Stop || !s_Queue.empty(); });
                if (s_Stop)
                    return;
                cs = s_Queue.front();
                s_Queue.pop_front();
            }
            Fetch(cs);
            // Be gentle with a free community API.
            std::unique_lock<std::mutex> lock(s_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::milliseconds(1500), []
                              { return s_Stop; }))
                return;
        }
    }
}
