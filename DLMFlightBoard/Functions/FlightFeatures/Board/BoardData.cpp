#include "Common.hpp"
#include "BoardData.h"

#include "Functions/FlightFeatures/Overhead/Routes.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "UI/Panels/Notification/Notification.h"

namespace Features::Flights::BoardData
{
    ViewModel English;
    ViewModel French;

    const ViewModel& Current()
    {
        return Lang::Fr() ? French : English;
    }

    void Step(double now, const std::vector<Aircraft>& traffic)
    {
        Tracker::Update(now, traffic, Traffic::Healthy(now));

        for (const auto& event : Tracker::TakeEvents())
            UI::Panels::PushNotification(event.Text, event.TextFr, event.Tone, event.Kind, now);
    }

    void Rebuild(double now)
    {
        {
            Lang::Scope english(Lang::Language::En);
            Tracker::Build(now, Traffic::Live, English);
        }
        {
            Lang::Scope french(Lang::Language::Fr);
            Tracker::Build(now, Traffic::Live, French);
        }

        for (ViewModel* board : {&English, &French})
            for (auto& overhead : board->Overhead)
                Routes::Lookup(overhead.Callsign, overhead.Airline, overhead.Route);
    }

    void Tick(double now)
    {
        static double s_NextStep = 0;
        static double s_NextBuild = 0;

        if (now >= s_NextStep)
        {
            Step(now, Traffic::Live);
            s_NextStep = now + 1.0;
        }

        // Both boards, 4x a second: nothing on them changes faster (planes move well under a
        // pixel in that time) and the UI animates between updates.
        if (now >= s_NextBuild || now < s_NextBuild - 1.0)
        {
            Rebuild(now);
            s_NextBuild = now + 0.25;
        }
    }
}
