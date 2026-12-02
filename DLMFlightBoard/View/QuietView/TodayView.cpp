#include "Common.hpp"
#include "QuietView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Quiet
{
    static constexpr float RowHeight = 29.f;
    static constexpr float FlightOutlookHeight = 23.f;

    void TodayView(D2D1_RECT_F panel, bool noUpcomingFlights, bool fillPanel)
    {
        const float bodyHeight = panel.bottom - panel.top - PanelHeaderHeight;
        if (bodyHeight < RowHeight + 5.f)
            return;

        const Style::StyleConfig& style = Style::Style;
        const std::vector<TodayItem>& today = BoardData::Current().Today;
        const bool compact = panel.right - panel.left < 490.f;
        const float outlookHeight = compact && noUpcomingFlights && bodyHeight >= RowHeight + FlightOutlookHeight + 12.f ? FlightOutlookHeight : 0.f;
        const size_t count = std::min(today.size(), static_cast<size_t>((bodyHeight - outlookHeight - 5.f) / RowHeight));
        const float rowSpace = RowHeight * static_cast<float>(std::max(count, size_t{1})) + 9.f + outlookHeight;
        const float height = PanelHeaderHeight + std::max(compact ? 48.f : 92.f, rowSpace);
        if (!fillPanel)
            panel.bottom = std::min(panel.bottom, panel.top + height);
        const wchar_t* noUpcoming = Lang::T(L"No upcoming flights listed", L"Aucun vol à venir affiché");
        const wchar_t* detail = noUpcomingFlights && !compact ? noUpcoming : Lang::T(L"Today", L"Aujourd'hui");
        DrawPanel(panel, Lang::T(L"Recent Flights", L"Vols récents"), style.Accent, detail);

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        const D2D1_COLOR_F text = Core::Color(style.Text);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        float baseline = panel.top + PanelHeaderHeight + 26.f;
        if (outlookHeight > 0.f)
        {
            const float footer = panel.bottom - outlookHeight;
            Core::HLine(left, right, footer, Core::Color(style.Border));
            Core::Text(Font::Foot, noUpcoming, left, footer + 16.f, soft, Align::Left, right - left);
        }
        if (today.empty())
        {
            Core::Text(Font::HeroText, Lang::T(L"No flights recorded today.", L"Aucun vol enregistré aujourd'hui."),
                       left, baseline, soft, Align::Left, right - left);
            return;
        }

        // The place column starts after the widest flight number, so none get cut off.
        const Font flightFont = compact ? Font::OverTitle : Font::HeroCount;
        float flightWidth = 0.f;
        for (size_t i = 0; i < count; ++i)
            flightWidth = std::max(flightWidth, Core::TextWidth(flightFont, today[i].Flight));
        const float placeX = left + std::max(compact ? 105.f : 142.f, 29.f + flightWidth + 14.f);
        for (size_t i = 0; i < count; ++i)
        {
            const TodayItem& item = today[i];
            const float heading = item.Arrival ? Widgets::PlaneHeading::Descending : Widgets::PlaneHeading::Climbing;
            Widgets::Plane({left + 9.f, baseline - 6.f}, heading, 0.51f, Core::Color(item.Arrival ? style.Info : style.Accent));
            Core::Text(flightFont, item.Flight, left + 29.f, baseline, text, Align::Left, placeX - left - 37.f);

            const wchar_t* state = item.Arrival ? (item.Estimated ? Lang::T(L"Arrived About ", L"Arrivé vers ") : Lang::T(L"Landed ", L"Posé à "))
                                               : (item.Estimated ? Lang::T(L"Left About ", L"Parti vers ") : Lang::T(L"Left ", L"Parti à "));
            const std::wstring time = (compact ? (item.Estimated ? L"≈ " : L"") : state) + FormatHHMM(item.Time);
            const float timeWidth = Core::Text(Font::OverText, time, right, baseline, soft, Align::Right).width;
            const std::wstring place = (item.Arrival ? Lang::T(L"From ", L"De ") : Lang::T(L"To ", L"Vers ")) + item.Place;
            const float placeWidth = right - timeWidth - placeX - 10.f;
            if (placeWidth > 0.f)
            {
                const Font font = compact ? Font::OverText : Font::HeroText;
                const std::wstring& label = compact && Core::TextWidth(font, place) > placeWidth ? item.Place : place;
                Core::Text(font, label, placeX, baseline, soft, Align::Left, placeWidth);
            }
            if (i + 1 < count)
                Core::HLine(left, right, baseline + 9.f, Core::Color(style.Border));
            baseline += RowHeight;
        }
    }
}
