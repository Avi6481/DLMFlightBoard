#include "Common.hpp"
#include "QuietView.h"

#include "Functions/WeatherFeatures/Metars/Metars.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Weather;

namespace View::Quiet
{
    static constexpr size_t MaxPlaces = 4;
    static constexpr float BreakBaseline = 14.f;
    static constexpr float FirstRow = 58.f;
    static constexpr float RowHeight = 46.f;
    static constexpr float IconSize = 28.f;
    static constexpr float TempX = 190.f;      // from the left edge
    static constexpr float ConditionX = 280.f; // from the left edge

    // WHERE YOU'RE GOING ─────────────────────
    // SUDBURY     ☁  −1°   Mostly Cloudy   24–33 km/h
    void PlacesView(float left, float right, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const std::vector<Metar>& stations = Metars::Stations;
        const double now = Core::g_Status.Now;

        if (stations.empty())
            return;
        Widgets::Break(Lang::T(L"WEATHER WHERE YOU'RE GOING", L"MÉTÉO À DESTINATION"), left, right, top + BreakBaseline);

        float baseline = top + FirstRow;
        for (size_t i = 0; i < std::min(stations.size(), MaxPlaces); ++i)
        {
            const Metar& metar = stations[i];
            Core::Text(Font::HeroLabel, metar.Place, left, baseline, Core::Color(S.TextSoft), Align::Left, TempX - IconSize - 24, 2.f);
            Widgets::Icon(Icons::WeatherIcon(metar.Wx, metar.Cover, Metars::IsDay(metar, now)), {left + TempX - IconSize / 2 - 12, baseline - 8}, IconSize, Core::Color(S.Text));
            Core::Text(Font::HeroDestSmall, Metars::Temperature(metar), left + TempX, baseline + 4, Core::Color(S.Text));

            const std::wstring wind = Metars::Wind(metar);
            float windWidth = wind.empty() ? 0.f : Core::Text(Font::OverText, wind, right, baseline, Core::Color(S.TextSoft), Align::Right).width + 20;
            Core::Text(Font::OverText, Metars::Condition(metar), left + ConditionX, baseline, Core::Color(S.Text), Align::Left, right - windWidth - left - ConditionX);
            baseline += RowHeight;
        }
    }

    // Weather: Environment and Climate Change Canada · flights: FlightAware
    void CreditsView(float left, float right, float baseline)
    {
        const Style::StyleConfig& S = Style::Style;
        Core::Text(Font::Foot, Lang::T(L"WEATHER ENVIRONMENT AND CLIMATE CHANGE CANADA  ·  AVIATIONWEATHER.GOV  ·  FLIGHTS FLIGHTAWARE",
                                       L"MÉTÉO ENVIRONNEMENT ET CHANGEMENT CLIMATIQUE CANADA  ·  AVIATIONWEATHER.GOV  ·  VOLS FLIGHTAWARE"),
                   right, baseline, Core::Color(S.TextDisabled), Align::Right, right - left, 1.f);
    }
}
