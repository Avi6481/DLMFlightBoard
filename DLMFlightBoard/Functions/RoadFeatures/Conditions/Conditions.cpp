#include "Common.hpp"
#include "Conditions.h"
#include "ConditionsInternal.h"

namespace Features::Roads::Conditions
{
    RoadSnapshot Latest;

    std::mutex g_Mutex;
    RoadSnapshot g_Data;
    std::vector<std::vector<RoadCamera>> g_Slots;
    std::vector<size_t> g_SlotPos;
    std::vector<RoadCamera> g_CamList;
    std::unordered_set<uint64_t> g_Placeholders;
    std::unordered_set<int> g_BadCameras;
    double g_CamListAt = 0;

    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static bool s_Kick = false; // CheckNow: ask again without waiting
    static std::thread s_Thread;

    bool Enabled()
    {
        const Config::Settings& settings = Config::g_Settings;
        return settings.RoadsEnabled && !settings.RoadsKey.empty() && !settings.RoadRoutes.empty();
    }

    static void Run()
    {
        double nextRoads = 0, nextImages = 0;
        for (;;)
        {
            double now = AppClock::RealNow();
            if (now >= nextRoads)
                nextRoads = now + (FetchRoads() ? 600 : 120);
            if (Config::g_Settings.RoadCameras)
            {
                if (now - g_CamListAt > 12 * 3600)
                    FetchCameraList();
                if (now >= nextImages)
                {
                    FetchImages(4); // a few at a time, so every image is a few minutes old at most
                    nextImages = now + 60;
                }
            }
            std::unique_lock<std::mutex> lock(g_Mutex);
            if (s_Cv.wait_for(lock, std::chrono::seconds(20), []
                              { return s_Stop || s_Kick; }) &&
                s_Stop)
                return;
            if (s_Kick)
                nextRoads = nextImages = 0;
            s_Kick = false;
        }
    }

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(g_Mutex);
            s_Stop = false;
        }
        if (!Enabled())
            return;
        s_Thread = std::thread(Run);
    }

    void Stop()
    {
        {
            std::lock_guard<std::mutex> lock(g_Mutex);
            s_Stop = true;
        }
        s_Cv.notify_all();
        if (s_Thread.joinable())
            s_Thread.join();
    }

    bool FetchOnce(bool withImages)
    {
        if (!Enabled())
            return false;
        bool ok = FetchRoads();
        if (Config::g_Settings.RoadCameras && withImages && FetchCameraList())
            FetchImages(64);
        return ok;
    }

    // 511 allows 10 calls a minute and one round is about 8, so at most once a minute.
    void CheckNow()
    {
        static double s_LastKick = 0;
        const double now = AppClock::RealNow();
        if (now - s_LastKick < 60)
            return;
        s_LastKick = now;
        {
            std::lock_guard<std::mutex> lock(g_Mutex);
            s_Kick = true;
        }
        Log(L"roads: checking now");
        s_Cv.notify_all();
    }

    void Refresh()
    {
        std::lock_guard<std::mutex> lock(g_Mutex);
        Latest = g_Data;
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
