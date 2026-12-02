#include "Common.hpp"
#include "QuietView.h"

#include "Functions/WeatherFeatures/Mine/MineWeather.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"

using namespace UI;
namespace Mine = Features::Weather::Mine;

namespace View::Quiet
{
    static void DrawReading(const std::wstring& label, const std::wstring& value, float left, float right, float baseline)
    {
        const Style::StyleConfig& style = Style::Style;
        const float valueWidth = Core::Text(Font::HeroCount, value, right, baseline, Core::Color(style.Text), Align::Right,
                                             (right - left) * 0.64f).width;
        Core::Text(Font::HeroText, label, left, baseline, Core::Color(style.TextSoft), Align::Left, right - left - valueWidth - 10.f);
    }

    float MineView(D2D1_RECT_F panel)
    {
        const Style::StyleConfig& style = Style::Style;
        const Mine::Observation& obs = Mine::Now;
        const bool available = Mine::HasNow(Core::g_Status.Now);
        const std::wstring updated = available ? Lang::T(L"Reading ", L"Relevé de ") + FormatHHMM(obs.Time) : L"";
        if (!available)
            panel.bottom = panel.top + EmptyPanelHeight;
        DrawPanel(panel, Lang::T(L"At the Mine", L"À la mine"), style.Early, updated);

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        if (!available)
        {
            Core::Text(Font::HeroText, Lang::T(L"No recent station reading.", L"Aucun relevé récent de la station."),
                       left, panel.top + 82.f, soft, Align::Left, right - left);
            return panel.bottom;
        }

        const float split = left + (right - left) * 0.47f;
        const float tempWidth = split - left - 10.f;
        const std::wstring temp = Mine::Degrees(obs.TempC);
        const Font tempFont = Core::TextWidth(Font::QuietTemp, temp) <= tempWidth ? Font::QuietTemp : Font::HeroTime;
        Core::Text(tempFont, temp, left, panel.top + 159.f, Core::Color(style.Text), Align::Left, tempWidth);

        std::wstring station;
        if (!obs.Station.empty())
            station = Lang::Fr() ? L"Station " + obs.Station : obs.Station + L" Station";
        if (obs.DistKm > 0)
        {
            if (!station.empty())
                station += L"  ·  ";
            station += std::to_wstring(static_cast<int>(std::lround(obs.DistKm))) + L" km";
        }
        const Font stationFont = Core::TextWidth(Font::HeroText, station) <= tempWidth ? Font::HeroText : Font::OverText;
        Core::Text(stationFont, station, left, panel.bottom - 20.f, soft, Align::Left, tempWidth);

        const float details = split + 20.f;
        Core::VLine(split, panel.top + 67.f, panel.bottom - 20.f, Core::Color(style.Border));
        const std::wstring wind = Mine::Wind(obs);
        const std::wstring humidity = obs.Humidity >= 0 ? std::to_wstring(obs.Humidity) + L" %" : L"—";
        DrawReading(Lang::T(L"Feels Like", L"Ressenti"), Mine::Degrees(Mine::FeelsLike(obs)), details, right, panel.top + 91.f);
        DrawReading(Lang::T(L"Wind", L"Vent"), wind.empty() ? L"—" : wind, details, right, panel.top + 142.f);
        DrawReading(Lang::T(L"Humidity", L"Humidité"), humidity, details, right, panel.top + 193.f);
        Core::HLine(details, right, panel.top + 108.f, Core::Color(style.Border));
        Core::HLine(details, right, panel.top + 159.f, Core::Color(style.Border));
        return panel.bottom;
    }
}
