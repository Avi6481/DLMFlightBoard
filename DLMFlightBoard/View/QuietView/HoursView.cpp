#include "Common.hpp"
#include "QuietView.h"

#include "Functions/WeatherFeatures/Mine/MineWeather.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Icon/Icon.h"

#include <array>

using namespace UI;
namespace Mine = Features::Weather::Mine;

namespace View::Quiet
{
    static constexpr size_t Columns = 8;
    static constexpr double StepSeconds = 2 * 3600;
    static constexpr double UnknownTemp = -200;

    float HoursView(D2D1_RECT_F panel)
    {
        const Style::StyleConfig& style = Style::Style;
        const double now = Core::g_Status.Now;
        std::array<const Mine::Hour*, Columns> hours{};
        size_t count = 0;
        double next = 0;
        double low = 0;
        double high = 0;
        bool hasTemps = false;
        for (const Mine::Hour& hour : Mine::Outlook.Hours)
        {
            if (hour.Time + 1800 < now || hour.Time < next)
                continue;

            if (hour.TempC > UnknownTemp)
            {
                low = hasTemps ? std::min(low, hour.TempC) : hour.TempC;
                high = hasTemps ? std::max(high, hour.TempC) : hour.TempC;
                hasTemps = true;
            }
            hours[count++] = &hour;
            next = hour.Time + StepSeconds;
            if (count == Columns)
                break;
        }

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        if (count == 0)
            panel.bottom = panel.top + EmptyPanelHeight;

        const wchar_t* detail = count > 0 ? Lang::T(L"Temperature (°C)", L"Température (°C)") : L"";
        DrawPanel(panel, Lang::T(L"Hourly Forecast", L"Prévisions horaires"), style.Early, detail);
        if (count == 0)
        {
            Core::Text(Font::HeroText, Lang::T(L"Hourly forecasts are unavailable.", L"Les prévisions horaires sont indisponibles."),
                       left, panel.top + 82.f, soft, Align::Left, right - left);
            return panel.bottom;
        }

        const float cell = (right - left) / static_cast<float>(std::max(count, size_t{4}));
        const bool compact = panel.bottom - panel.top < 340.f;
        const float chartTop = panel.top + (compact ? 135.f : 163.f);
        const float chartBottom = panel.bottom - (compact ? 81.f : 128.f);
        const float chartHeight = chartBottom - chartTop;
        const D2D1_COLOR_F line = Core::Color(style.Border);
        const D2D1_COLOR_F text = Core::Color(style.Text);
        const D2D1_COLOR_F accent = Core::Color(style.Early);

        for (int i = 0; i < 3; ++i)
            Core::HLine(left, right, chartTop + chartHeight * i / 2, line);

        Core::HLine(left, right, panel.bottom - (compact ? 71.f : 105.f), line);
        Core::Text(Font::OverText, Lang::T(L"Chance of Precipitation", L"Risque de précipitations"), left, panel.bottom - (compact ? 51.f : 78.f), soft);

        // Keep a small temperature swing from filling the whole chart.
        const double range = std::max(4.0, high - low + 2.0);
        const double midpoint = (high + low) / 2.0;
        std::array<D2D1_POINT_2F, Columns> points{};
        for (size_t i = 0; i < count; ++i)
        {
            const Mine::Hour& hour = *hours[i];
            const float x = left + cell * (static_cast<float>(i) + 0.5f);
            const bool hasTemp = hour.TempC > UnknownTemp;
            const float tempY = hasTemp ? chartTop + chartHeight * static_cast<float>(0.5 + (midpoint - hour.TempC) / range)
                                        : chartTop + chartHeight * 0.5f;
            points[i] = {x, tempY};
            if (i > 0 && hasTemp && hours[i - 1]->TempC > UnknownTemp && hour.Time - hours[i - 1]->Time == StepSeconds)
                Core::Line(points[i - 1], points[i], accent, 2.5f);

            Core::Text(Font::HeroText, FormatHHMM(hour.Time), x, panel.top + (compact ? 67.f : 79.f), soft, Align::Center);
            if (hour.Icon >= 0)
                Widgets::Icon(Icons::CanadaIcon(hour.Icon), {x, panel.top + (compact ? 92.f : 111.f)}, compact ? 24.f : 30.f, text);

            const float bar = std::min(64.f, cell - 14.f);
            const float barLeft = x - bar / 2;
            const float barY = panel.bottom - (compact ? 41.f : 61.f);
            const bool hasPop = hour.Pop >= 0 && hour.Pop <= 100;
            Core::RectFilled({barLeft, barY, barLeft + bar, barY + 5.f}, line, 2.5f);
            if (hasPop && hour.Pop > 0)
                Core::RectFilled({barLeft, barY, barLeft + bar * hour.Pop / 100.f, barY + 5.f}, Core::Color(style.Info), 2.5f);
            Core::Text(Font::HeroText, hasPop ? std::to_wstring(hour.Pop) + L" %" : L"—", x, panel.bottom - (compact ? 12.f : 27.f),
                       hasPop ? text : soft, Align::Center);
        }

        for (size_t i = 0; i < count; ++i)
        {
            const Mine::Hour& hour = *hours[i];
            if (hour.TempC > UnknownTemp)
            {
                Core::CircleFilled(points[i], 6.f, Core::Color(style.Panel));
                Core::Circle(points[i], 4.5f, accent, 2.f);
            }
            Core::Text(Font::Flight, Mine::Degrees(hour.TempC), points[i].x, points[i].y - 13.f, text, Align::Center);
        }
        return panel.bottom;
    }
}
