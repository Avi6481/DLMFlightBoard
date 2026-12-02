#include "Common.hpp"
#include "QuietView.h"

#include "Functions/WeatherFeatures/Mine/MineWeather.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
namespace Mine = Features::Weather::Mine;

namespace View::Quiet
{
    static void DrawSummary(const std::wstring& summary, float left, float baseline, float width, D2D1_COLOR_F color)
    {
        if (Core::TextWidth(Font::OverText, summary) > width)
        {
            for (size_t space = summary.rfind(L' '); space != std::wstring::npos && space > 0; space = summary.rfind(L' ', space - 1))
            {
                if (Core::TextWidth(Font::OverText, summary.substr(0, space)) > width)
                    continue;
                Core::Text(Font::OverText, summary.substr(0, space), left, baseline, color, Align::Left, width);
                Core::Text(Font::OverText, summary.substr(space + 1), left, baseline + 20.f, color, Align::Left, width);
                return;
            }
        }
        Core::Text(Font::OverText, summary, left, baseline, color, Align::Left, width);
    }

    static void DrawPeriod(const Mine::Period& period, D2D1_RECT_F rect)
    {
        const Style::StyleConfig& style = Style::Style;
        const D2D1_COLOR_F accent = Core::Color(period.High ? style.Accent : style.Info);
        const D2D1_COLOR_F text = Core::Color(style.Text);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        const float left = rect.left + 13.f;
        const float width = rect.right - left - 13.f;
        Widgets::Card(rect, Core::Color(style.Panel), accent);

        const std::wstring name = Mine::Name(period);
        const Font nameFont = Core::TextWidth(Font::HeroText, name) <= width ? Font::HeroText : Font::OverText;
        Core::Text(nameFont, name, left, rect.top + 27.f, text, Align::Left, width);
        if (period.Icon >= 0)
            Widgets::Icon(Icons::CanadaIcon(period.Icon), {left + 17.f, rect.top + 61.f}, 34.f, accent);
        const float tempX = left + 43.f;
        const float tempWidth = Core::Text(Font::HeroDestSmall, Mine::Degrees(period.TempC), tempX, rect.top + 72.f, text, Align::Left, width - 43.f).width;
        const float labelX = tempX + tempWidth + 8.f;
        const float labelWidth = rect.right - 13.f - labelX;
        if (period.TempC > -200 && labelWidth > 0)
            Core::Text(Font::OverText, period.High ? Lang::T(L"High", L"Max.") : Lang::T(L"Low", L"Min."), labelX, rect.top + 70.f, soft, Align::Left, labelWidth);

        DrawSummary(Mine::Summary(period), left, rect.top + 104.f, width, text);
        if (period.WindChill > -200 && period.WindChill < period.TempC)
        {
            const std::wstring chill = Lang::T(L"Wind Chill ", L"Ressenti ") + Mine::Degrees(period.WindChill);
            Core::Text(Font::OverText, chill, left, rect.bottom - 13.f, soft, Align::Left, width);
        }
    }

    float ForecastView(D2D1_RECT_F panel)
    {
        const Style::StyleConfig& style = Style::Style;
        const Mine::Forecast& outlook = Mine::Outlook;
        std::wstring title = Lang::T(L"Regional Forecast", L"Prévisions régionales");
        if (!outlook.Place.empty())
            title += L"  ·  " + outlook.Place;

        std::wstring daylight;
        if (outlook.Sunrise > 0 && outlook.Sunset > 0)
        {
            daylight = Lang::T(L"Sunrise ", L"Lever ") + FormatHHMM(outlook.Sunrise) + L"  ·  " +
                       Lang::T(L"Sunset ", L"Coucher ") + FormatHHMM(outlook.Sunset);
        }
        const size_t count = std::min(outlook.Periods.size(), size_t{4});
        if (count == 0)
            panel.bottom = panel.top + EmptyPanelHeight;
        DrawPanel(panel, title, style.Info, daylight);

        const float top = panel.top + PanelHeaderHeight + 12.f;
        const float inset = 12.f;
        const float gap = 10.f;
        if (count == 0)
        {
            Core::Text(Font::HeroText, Lang::T(L"The regional forecast is unavailable.", L"Les prévisions régionales sont indisponibles."), panel.left + PanelPadding,
                       panel.top + 82.f, Core::Color(style.TextSoft), Align::Left, panel.right - panel.left - 2.f * PanelPadding);
            return panel.bottom;
        }

        const float width = (panel.right - panel.left - inset * 2.f - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
        for (size_t i = 0; i < count; ++i)
        {
            const float left = Core::Snap(panel.left + inset + (width + gap) * static_cast<float>(i));
            DrawPeriod(outlook.Periods[i], {left, top, Core::Snap(left + width), panel.bottom - inset});
        }
        return panel.bottom;
    }
}
