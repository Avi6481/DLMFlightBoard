#include "Common.hpp"
#include "BoardView.h"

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
    static constexpr float Height = 132.f;
    static constexpr float GapAbove = 12.f;
    static constexpr size_t MaxStations = 4;

    // SUDBURY
    // [icon] 6°  ↑ 22 km/h
    // Light Showers
    static void DrawStation(const Metar& metar, float x, float top, float width)
    {
        const Style::StyleConfig& S = Style::Style;
        const double now = Core::g_Status.Now;

        Core::Text(Font::HeroLabel, metar.Place, x, top + 18, Core::Color(S.TextSoft), Align::Left, width, 2.f);
        Widgets::Icon(Icons::WeatherIcon(metar.Wx, metar.Cover, Metars::IsDay(metar, now)), {x + 18, top + 50}, 36, Core::Color(S.Text));

        const float temperatureX = x + 46;
        float windX = temperatureX + Core::Text(Font::HeroDestSmall, Metars::Temperature(metar), temperatureX, top + 62, Core::Color(S.Text)).width + 12;

        // The arrow points the way the wind blows.
        const bool blowing = metar.WindKt > 0;
        if (blowing && metar.WindDir >= 0)
        {
            Widgets::Icon(Icons::Icon::WindArrow, {windX + 6, top + 54}, 12, Core::Color(S.TextSoft), static_cast<float>(metar.WindDir) + 180.f);
            windX += 16;
        }
        Core::Text(Font::OverText, Metars::Wind(metar), windX, top + 60, Core::Color(S.TextSoft), Align::Left, blowing ? x + width - windX : 0.f);

        Core::Text(Font::OverText, Metars::Condition(metar), x, top + 88, Core::Color(S.TextSoft), Align::Left, width);
    }

    // WEATHER ───────────────────────────────────────────────
    //  SUDBURY     │  NORTH BAY   │  TIMMINS     │  TORONTO
    void WeatherView()
    {
        const std::vector<Metar>& stations = Metars::Stations;
        if (stations.empty())
        {
            Widgets::SetColumnBottom(Widgets::ColumnBottom() - GapAbove);
            return;
        }

        const float top = Core::Snap(Widgets::ColumnBottom() - Height);
        const float bottom = Widgets::ColumnBottom();
        const float left = Widgets::ColumnLeft();
        const float right = Widgets::ColumnRight();
        Widgets::SetColumnBottom(top - GapAbove);

        Widgets::Break(Lang::T(L"WEATHER", L"MÉTÉO"), left + 4, right - 4, top + 20);

        const size_t count = std::min(stations.size(), MaxStations);
        const float cellTop = top + 36;
        const float cellWidth = (right - left) / count;
        for (size_t i = 0; i < count; ++i)
        {
            const float cellLeft = left + i * cellWidth;
            if (i > 0)
                Core::VLine(cellLeft, cellTop + 6, bottom - 4, Core::Color(Style::Style.Border, 0.5f));

            DrawStation(stations[i], cellLeft + (i > 0 ? 18.f : 4.f), cellTop, cellWidth - 22);
        }
    }
}
