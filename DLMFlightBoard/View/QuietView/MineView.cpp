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
    static constexpr float LabelBaseline = 14.f;
    static constexpr float TempBaseline = 196.f;  // the big number
    static constexpr float DetailGap = 40.f;      // details right of the number
    static constexpr float FeelsBaseline = 110.f;
    static constexpr float WindBaseline = 150.f;
    static constexpr float HumidityBaseline = 188.f;
    static constexpr float Height = 220.f;

    // AT THE MINE  ·  KESAGAMI STATION, 45 KM  ·  12:00
    // −5°   FEELS LIKE −12
    //       Wind NW 15–38 km/h
    //       Humidity 79 %
    float MineView(float left, float right, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const double now = Core::g_Status.Now;
        const Mine::Observation& obs = Mine::Now;

        if (!Mine::HasNow(now))
        {
            Core::Text(Font::HeroLabel, Lang::T(L"AT THE MINE", L"À LA MINE"), left, top + LabelBaseline, Core::Color(S.TextDisabled), Align::Left, 0.f, 3.f);
            Core::Text(Font::HeroText, Lang::T(L"The weather at the mine shows here as soon as Environment Canada's station reports it.",
                                               L"La météo à la mine s'affiche ici dès que la station d'Environnement Canada la transmet."),
                       left, top + 64, Core::Color(S.TextSoft), Align::Left, right - left);
            return top + 90;
        }

        std::wstring label = Lang::T(L"AT THE MINE", L"À LA MINE");
        if (!obs.Station.empty())
        {
            label += Lang::Fr() ? L"  ·  STATION " + Lang::Upper(obs.Station) : L"  ·  " + Lang::Upper(obs.Station) + L" STATION";
            if (obs.DistKm > 0)
                label += L", " + std::to_wstring(static_cast<int>(std::lround(obs.DistKm / 5) * 5)) + L" KM";
        }
        label += L"  ·  " + FormatHHMM(obs.Time);
        Core::Text(Font::HeroLabel, label, left, top + LabelBaseline, Core::Color(S.TextDisabled), Align::Left, right - left, 3.f);

        const float tempWidth = Core::Text(Font::NightClock, Mine::Degrees(obs.TempC), left - 6, top + TempBaseline, Core::Color(S.Text), Align::Left, 0.f, 1.f).width;
        const float x = left + tempWidth + DetailGap;

        const double feels = Mine::FeelsLike(obs);
        if (std::lround(feels) < std::lround(obs.TempC))
            Core::Text(Font::HeroDestSmall, Lang::T(L"FEELS LIKE ", L"RESSENTI ") + Mine::Degrees(feels), x, top + FeelsBaseline, Core::Color(S.Text), Align::Left, right - x, 1.f);

        const std::wstring wind = Mine::Wind(obs);
        if (!wind.empty())
            Core::Text(Font::HeroText, Lang::T(L"Wind ", L"Vent ") + wind, x, top + WindBaseline, Core::Color(S.TextSoft), Align::Left, right - x);
        if (obs.Humidity >= 0)
            Core::Text(Font::HeroText, Lang::T(L"Humidity ", L"Humidité ") + std::to_wstring(obs.Humidity) + L" %", x, top + HumidityBaseline, Core::Color(S.TextSoft), Align::Left, right - x);

        return top + Height;
    }
}
