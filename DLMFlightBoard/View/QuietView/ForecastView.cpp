#include "Common.hpp"
#include "QuietView.h"

#include "Functions/WeatherFeatures/Mine/MineWeather.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
namespace Mine = Features::Weather::Mine;

namespace View::Quiet
{
    static constexpr size_t MaxPeriods = 4;
    static constexpr float BreakBaseline = 14.f;
    static constexpr float CardsTop = 34.f;
    static constexpr float CardHeight = 226.f;
    static constexpr float CardGap = 16.f;
    static constexpr float Pad = 22.f;
    static constexpr float IconSize = 48.f;
    static constexpr float SunGap = 40.f; // sunrise and sunset under the cards

    // Splits at the last space that lets the first line fit; the second line ends in an ellipsis
    // if it still doesn't.
    static std::pair<std::wstring, std::wstring> TwoLines(Font font, const std::wstring& text, float width)
    {
        if (Core::TextWidth(font, text) <= width)
            return {text, L""};
        for (size_t space = text.rfind(L' '); space != std::wstring::npos && space > 0; space = text.rfind(L' ', space - 1))
            if (Core::TextWidth(font, text.substr(0, space)) <= width)
                return {text.substr(0, space), text.substr(space + 1)};
        return {text, L""};
    }

    // ┌─────────────────┐
    // │ TONIGHT         │
    // │ ☁  −13°         │
    // │    LOW          │
    // │ Chance of       │
    // │ flurries        │
    // └─────────────────┘
    static void DrawPeriod(const Mine::Period& period, const D2D1_RECT_F& card)
    {
        const Style::StyleConfig& S = Style::Style;
        const float left = card.left + Pad;
        const float width = card.right - card.left - Pad * 2;

        Widgets::Card(card, Core::Color(S.Panel), Core::Color(period.High ? S.Accent : S.Info));
        Core::Text(Font::HeroLabel, Lang::Upper(Mine::Name(period)), left, card.top + 34, Core::Color(S.TextSoft), Align::Left, width, 2.f);

        Widgets::Icon(Icons::CanadaIcon(period.Icon), {left + IconSize / 2, card.top + 84}, IconSize, Core::Color(S.Text));
        const float tempX = left + IconSize + 16;
        Core::Text(Font::HeroDestSmall, Mine::Degrees(period.TempC), tempX, card.top + 94, Core::Color(S.Text), Align::Left, card.right - Pad - tempX, 1.f);
        Core::Text(Font::OverText, period.High ? Lang::T(L"HIGH", L"MAX") : Lang::T(L"LOW", L"MIN"), tempX, card.top + 118, Core::Color(S.TextDisabled), Align::Left, 0.f, 2.f);

        const auto lines = TwoLines(Font::OverText, Mine::Summary(period), width);
        Core::Text(Font::OverText, lines.first, left, card.top + 154, Core::Color(S.Text), Align::Left, width);
        Core::Text(Font::OverText, lines.second, left, card.top + 176, Core::Color(S.Text), Align::Left, width);
        if (period.WindChill > -200 && period.WindChill < period.TempC)
            Core::Text(Font::OverText, Lang::T(L"Wind chill ", L"Refroidissement ") + Mine::Degrees(period.WindChill), left, card.top + 204, Core::Color(S.TextSoft), Align::Left, width);
    }

    // FORECAST · COCHRANE AREA ─────────────────────────
    // [ TODAY ] [ TONIGHT ] [ TUESDAY ] [ TUESDAY NIGHT ]
    // Sunrise 07:54  ·  Sunset 16:33
    float ForecastView(float left, float right, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const Mine::Forecast& outlook = Mine::Outlook;

        std::wstring title = Lang::T(L"FORECAST", L"PRÉVISIONS");
        if (!outlook.Place.empty())
            title += Lang::T(L"  ·  ", L"  ·  RÉGION DE ") + Lang::Upper(outlook.Place) + Lang::T(L" AREA", L"");
        Widgets::Break(title, left, right, top + BreakBaseline);

        if (outlook.Periods.empty())
        {
            Core::Text(Font::HeroText, Lang::T(L"The forecast shows here as soon as Environment Canada sends it.",
                                               L"Les prévisions s'affichent ici dès qu'Environnement Canada les transmet."),
                       left, top + CardsTop + 40, Core::Color(S.TextSoft), Align::Left, right - left);
            return top + CardsTop + 60;
        }

        const size_t count = std::min(outlook.Periods.size(), MaxPeriods);
        const float cardWidth = (right - left - CardGap * (count - 1)) / count;
        for (size_t i = 0; i < count; ++i)
        {
            const float x = Core::Snap(left + i * (cardWidth + CardGap));
            DrawPeriod(outlook.Periods[i], {x, top + CardsTop, Core::Snap(x + cardWidth), top + CardsTop + CardHeight});
        }

        float bottom = top + CardsTop + CardHeight;
        if (outlook.Sunrise > 0 && outlook.Sunset > 0)
        {
            const std::wstring sun = Lang::T(L"Sunrise ", L"Lever du soleil ") + FormatHHMM(outlook.Sunrise) + L"  ·  " +
                                     Lang::T(L"Sunset ", L"Coucher du soleil ") + FormatHHMM(outlook.Sunset);
            Widgets::Icon(Icons::Icon::Sun, {left + 10, bottom + SunGap - 7}, 20, Core::Color(S.Accent));
            Core::Text(Font::HeroText, sun, left + 32, bottom + SunGap, Core::Color(S.TextSoft));
            bottom += SunGap;
        }
        return bottom;
    }
}
