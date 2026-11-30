#include "Common.hpp"
#include "Features.h"

#include "FileManager/Settings.h"
#include "Main/Options.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/FlightFeatures/Demo/Demo.h"
#include "Functions/FlightFeatures/Logs/FlightLog.h"
#include "Functions/FlightFeatures/Logs/TrackLog.h"
#include "Functions/FlightFeatures/Overhead/Routes.h"
#include "Functions/FlightFeatures/Provider/AeroApi.h"
#include "Functions/FlightFeatures/Schedule/ScheduleFile.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "Functions/NewsFeatures/Headlines/Headlines.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"
#include "Functions/WeatherFeatures/Alerts/Alerts.h"
#include "Functions/WeatherFeatures/Aurora/Aurora.h"
#include "Functions/WeatherFeatures/Metars/Metars.h"

namespace Features
{
    void Start(const std::wstring& configDir, bool screenshot)
    {
        const Config::Settings& settings = Config::g_Settings;
        const bool demo = Main::g_Options.Demo;
        const double now = AppClock::Now();

        if (!Main::g_Options.AeroFile.empty())
        {
            std::wstring err;
            if (!Flights::AeroApi::LoadFile(Main::g_Options.AeroFile, err))
                Log(L"aeroapi file: %s", err.c_str());
        }
        else if (settings.Aeroapi.Enabled && !screenshot && !demo)
            Flights::AeroApi::Start(); // screenshots never spend API credit

        if (settings.OverheadRoutes && settings.ShowOtherTraffic && !screenshot)
            Flights::Routes::Start(); // screenshots resolve inline

        if (!screenshot)
        {
            Roads::Conditions::Start(); // real road data in the demo too: it isn't flight data
            News::Headlines::Start();
        }

        if (demo)
        {
            Flights::Demo::Enabled = true;
            Flights::Demo::Build();
            Flights::Traffic::SetDemo(true);
        }
        else if (!screenshot)
        {
            Flights::Tracker::Restore(Flights::FlightLog::Read(now));
            Flights::Tracker::OnCompleted(Flights::FlightLog::Append);
            Flights::TrackLogFile::Prune(now);
            Flights::Tracker::RestoreTracks(LocalDateOf(now).Key(), Flights::TrackLogFile::Read(LocalDateOf(now)));
            Flights::Tracker::OnTrackPoint(Flights::TrackLogFile::Append);
        }

        // The real schedule in both modes; in the demo it's the recorded day's own rotation.
        Flights::ScheduleFile::Load(configDir);
        if (!demo && settings.Feeds.empty())
            Log(L"no ADS-B feeds configured in settings.json");

        if (!screenshot)
        {
            if (!demo)
                Flights::Traffic::Start();

            // Weather, alerts and the northern lights are always live; only aircraft are simulated.
            Weather::Metars::Start();
            if (settings.WeatherAlerts)
                Weather::Alerts::Start();
            if (settings.Aurora)
                Weather::Aurora::Start();
        }

        if (demo)
        {
            Flights::Demo::Preroll(now);
            Flights::Traffic::Ingest(Flights::Demo::Sample(now), L"DEMO", now);
        }
    }

    void FetchOnce(double now)
    {
        const Config::Settings& settings = Config::g_Settings;

        if (!Flights::Demo::Enabled)
            Flights::Traffic::FetchOnce();
        if (settings.WeatherEnabled)
            Weather::Metars::FetchOnce();
        if (settings.WeatherAlerts)
            Weather::Alerts::FetchOnce();
        if (settings.Aurora)
            Weather::Aurora::FetchOnce();

        Flights::AeroApi::Tick();
        Flights::Traffic::Refresh();
        Weather::Metars::Refresh();
        Weather::Alerts::Refresh();
        Weather::Aurora::Refresh();

        if (settings.RoadsEnabled)
            Roads::Conditions::FetchOnce(true); // live roads even in the demo
        Roads::Conditions::Refresh();
        News::Headlines::FetchOnce();
        News::Headlines::Refresh();

        Flights::BoardData::Step(now, Flights::Traffic::Live);
        Flights::BoardData::Rebuild(now);
        if (settings.OverheadRoutes && settings.ShowOtherTraffic)
        {
            for (auto& overhead : Flights::BoardData::English.Overhead)
                Flights::Routes::ResolveNow(overhead.Callsign);
            Flights::BoardData::Rebuild(now); // again, now that the airline names are in
        }
    }

    void Tick(double now)
    {
        Flights::AeroApi::Tick();
        Flights::Demo::Tick(now);
        Flights::Traffic::Tick(now);
        Weather::Metars::Tick(now);
        Flights::ScheduleFile::Tick(now);
        Flights::BoardData::Tick(now);
        Roads::Conditions::Tick(now);
        News::Headlines::Tick(now);
        Weather::Aurora::Tick(now);
        Weather::Alerts::Tick(now);
    }

    void Stop()
    {
        Flights::Traffic::Stop();
        Weather::Metars::Stop();
        Flights::AeroApi::Stop();
        Weather::Alerts::Stop();
        Weather::Aurora::Stop();
        Roads::Conditions::Stop();
        News::Headlines::Stop();
        Flights::Routes::Stop();
    }
}
