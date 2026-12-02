#include "Common.hpp"
#include "QuietView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/WeatherFeatures/Metars/Metars.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Weather;

namespace View::Quiet
{
    static constexpr size_t MaxPlaces = 5;
    static constexpr float RowHeight = 34.f;

    static void DrawPlace(const Metar& metar, float left, float right, float baseline, bool nextStop)
    {
        const Style::StyleConfig& style = Style::Style;
        const D2D1_COLOR_F text = Core::Color(style.Text);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        const float width = right - left;
        const float iconX = left + width * 0.27f;
        const float tempX = left + width * 0.33f;
        const float conditionX = left + width * 0.46f;

        Core::Text(Font::OverTitle, metar.Place, left, baseline, nextStop ? Core::Color(style.Info) : text, Align::Left, iconX - left - 21.f);
        Widgets::Icon(metar.IconCode >= 0 ? Icons::CanadaIcon(metar.IconCode) : Icons::WeatherIcon(metar.Wx, metar.Cover, Metars::IsDay(metar, Core::g_Status.Now)), {iconX, baseline - 6.f}, 22.f, Core::Color(style.Info));
        Core::Text(Font::HeroCount, Metars::Temperature(metar), tempX, baseline + 2.f, text, Align::Left, conditionX - tempX - 8.f);

        const std::wstring wind = Metars::Wind(metar);
        const float windWidth = Core::Text(Font::OverText, wind, right, baseline, soft, Align::Right, width * 0.27f).width;
        Core::Text(Font::OverText, Metars::Condition(metar), conditionX, baseline, soft, Align::Left, right - windWidth - conditionX - 14.f);
    }

    float PlacesView(float left, float right, float top)
    {
        const Style::StyleConfig& style = Style::Style;
        const std::vector<Metar>& stations = Metars::Stations;
        const size_t count = std::min(stations.size(), MaxPlaces);
        const float bottom = top + PanelHeaderHeight + std::max(61.f, static_cast<float>(count) * RowHeight + 6.f);
        DrawPanel({left, top, right, bottom}, Lang::T(L"Destination Weather", L"Météo à destination"), style.Info);

        left += PanelPadding;
        right -= PanelPadding;
        if (count == 0)
        {
            Core::Text(Font::HeroText, Lang::T(L"Airport weather reports are unavailable.", L"Les relevés météo des aéroports sont indisponibles."),
                       left, top + 82.f, Core::Color(style.TextSoft), Align::Left, right - left);
            return bottom;
        }

        const std::string& destination = Features::Flights::BoardData::Current().Next.DestCode;
        const auto match = std::find_if(stations.begin(), stations.end(), [&](const Metar& metar)
                                       { return metar.Station == destination; });
        const Metar* nextStop = match == stations.end() ? nullptr : &*match;
        float baseline = top + PanelHeaderHeight + 26.f;
        size_t drawn = 0;
        if (nextStop)
        {
            DrawPlace(*nextStop, left, right, baseline, true);
            baseline += RowHeight;
            ++drawn;
        }
        for (const Metar& metar : stations)
        {
            if (drawn == count)
                break;
            if (&metar == nextStop)
                continue;

            DrawPlace(metar, left, right, baseline, false);
            baseline += RowHeight;
            ++drawn;
        }
        return bottom;
    }
}
