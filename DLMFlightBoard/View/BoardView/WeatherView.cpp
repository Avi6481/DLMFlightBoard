#include "Common.hpp"
#include "BoardView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/WeatherFeatures/Metars/Metars.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Weather;

namespace View::Board
{
    static constexpr float Height = 108.f;
    static constexpr float HeaderHeight = 30.f;
    static constexpr float GapAbove = 6.f;
    static constexpr size_t MaxStations = 4;

    // SUDBURY
    // [icon] 6°  ↑ 22 km/h
    // Light Showers
    static void DrawStation(const Metar& metar, float x, float top, float width, bool nextStop)
    {
        const Style::StyleConfig& S = Style::Style;
        const double now = Core::g_Status.Now;

        Core::Text(Font::HeroLabel, metar.Place, x, top + 17.f, Core::Color(nextStop ? S.Info : S.TextSoft), Align::Left, width, 1.f);
        Widgets::Icon(metar.IconCode >= 0 ? Icons::CanadaIcon(metar.IconCode) : Icons::WeatherIcon(metar.Wx, metar.Cover, Metars::IsDay(metar, now)), {x + 13.f, top + 39.f}, 26.f, Core::Color(S.Info));

        const float temperatureX = x + 34.f;
        float windX = temperatureX + Core::Text(Font::Flight, Metars::Temperature(metar), temperatureX, top + 47.f, Core::Color(S.Text)).width + 7.f;
        const std::wstring wind = Metars::Wind(metar);
        const float windWidth = Core::TextWidth(Font::Foot, wind);

        // The arrow points the way the wind blows.
        if (metar.WindKt > 0 && metar.WindDir >= 0 && windX + 15.f + windWidth <= x + width)
        {
            Widgets::Icon(Icons::Icon::WindArrow, {windX + 5.f, top + 42.f}, 10.f, Core::Color(S.TextSoft), static_cast<float>(metar.WindDir) + 180.f);
            windX += 15.f;
        }
        if (windX < x + width)
        {
            const Font windFont = windX + windWidth <= x + width ? Font::Foot : Font::Colhead;
            Core::Text(windFont, wind, windX, top + 47.f, Core::Color(S.TextSoft), Align::Left, x + width - windX);
        }

        Core::Text(Font::OverText, Metars::Condition(metar), x, top + 69.f, Core::Color(S.TextSoft), Align::Left, width);
    }

    // WEATHER ───────────────────────────────────────────────
    //  SUDBURY     │  NORTH BAY   │  TIMMINS     │  TORONTO
    void WeatherView()
    {
        const std::vector<Metar>& stations = Metars::Stations;
        if (stations.empty() || Widgets::Remaining() < Height)
        {
            Widgets::SetColumnBottom(Widgets::ColumnBottom() - GapAbove);
            return;
        }

        const float top = Core::Snap(Widgets::ColumnBottom() - Height);
        const float left = Widgets::ColumnLeft();
        const float right = Widgets::ColumnRight();
        Widgets::SetColumnBottom(top - GapAbove);

        const float inset = Widgets::g_BreakStyle.Inset;
        Widgets::Break(Lang::T(L"DESTINATION WEATHER", L"MÉTÉO À DESTINATION"), left + inset, right - inset, top + Widgets::g_BreakStyle.Baseline);

        const size_t count = std::min(stations.size(), MaxStations);
        const std::string& destination = Features::Flights::BoardData::Current().Next.DestCode;
        const float cellTop = top + HeaderHeight;
        const float cellWidth = (right - left) / count;
        for (size_t i = 0; i < count; ++i)
            DrawStation(stations[i], left + inset + i * cellWidth, cellTop, cellWidth - 18.f, stations[i].Station == destination);
    }
}
