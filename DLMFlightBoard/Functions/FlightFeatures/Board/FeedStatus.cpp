#include "Common.hpp"
#include "FeedStatus.h"

#include "Functions/FlightFeatures/Provider/AeroApi.h"
#include "Functions/FlightFeatures/Provider/FlightAwareWeb.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"

namespace Features::Flights::FeedStatus
{
    // A source is only named once data has really come from it.
    std::wstring Attribution()
    {
        const FeedHealth health = Traffic::Health();
        AeroApiHealth aero = AeroApi::Health();
        if (!aero.Enabled)
            aero = FlightAwareWeb::Health();

        std::vector<std::wstring> sources;
        if (Roads::Conditions::Latest.Updated > 0)
            sources.push_back(Lang::T(L"ROADS ONTARIO 511", L"ROUTES ONTARIO 511"));

        if (health.Demo)
            sources.push_back(Lang::T(L"DEMO  ·  REPLAY OF A RECORDED DAY", L"DÉMO  ·  REPRISE D'UNE JOURNÉE RÉELLE"));
        else if (!health.Source.empty())
            sources.push_back(L"ADS-B " + health.Source + L" (ODBL)");

        if (aero.Enabled && aero.LastOk > 0)
            sources.push_back(L"FLIGHTAWARE");

        std::wstring text;
        for (const std::wstring& source : sources)
            text += (text.empty() ? L"" : L"  ·  ") + source;
        return text;
    }
}
