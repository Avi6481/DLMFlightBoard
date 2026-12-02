#include "Common.hpp"
#include "QuietView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/FlightFeatures/Board/FeedStatus.h"
#include "Functions/NewsFeatures/Headlines/Headlines.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Panels/Header/Header.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Card/Card.h"

using namespace UI;

namespace View::Quiet
{
    static constexpr float Margin = 30.f;
    static constexpr float Gap = 14.f;
    static constexpr float HeroHeight = 218.f;
    static constexpr float ForecastHeight = 226.f;
    static constexpr float RecentFlightsSpace = 152.f;
    static constexpr float MinRecentFlightsSpace = 110.f;
    static constexpr float HeadlinesSpace = 236.f;
    static constexpr float MinHeadlinesSpace = 118.f;
    static constexpr float CompactHoursHeight = 260.f;
    static constexpr float MinWidth = 1280.f;

    void DrawPanel(D2D1_RECT_F panel, const std::wstring& title, uint32_t accent, const std::wstring& detail)
    {
        const Style::StyleConfig& style = Style::Style;
        Widgets::Card(panel, Core::Color(style.PanelLight), Core::Color(accent), 1.f, true);

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        const float baseline = panel.top + 29.f;
        const float detailWidth = Core::Text(Font::OverText, detail, right, baseline - 1.f, Core::Color(style.TextSoft), Align::Right,
                                             (right - left) * 0.55f).width;
        Core::Text(Font::HeroCount, title, left, baseline, Core::Color(accent), Align::Left,
                   right - left - (detailWidth > 0 ? detailWidth + Gap : 0.f));
        Core::HLine(left, right, panel.top + PanelHeaderHeight, Core::Color(accent, 0.24f));
    }

    static void DrawCredits(float left, float right, float baseline)
    {
        const D2D1_COLOR_F color = Core::Color(Style::Style.TextSoft);
        Core::Text(Font::Foot, Features::Flights::FeedStatus::Attribution(), left, baseline, color, Align::Left, (right - left) * 0.42f);
        Core::Text(Font::Foot, Lang::T(L"Weather: Environment and Climate Change Canada · AviationWeather.gov",
                                     L"Météo : Environnement et Changement climatique Canada · AviationWeather.gov"),
                   right, baseline, color, Align::Right, (right - left) * 0.56f);
    }

    void View()
    {
        const Style::LayoutConfig& layout = Style::Layout;
        const Features::Flights::ViewModel& board = Features::Flights::BoardData::Current();
        const bool compact = Style::Style.Quiet.CompactEmptyFlights;
        const bool showDeparture = board.Next.Valid || !compact;
        const bool showArrival = board.NextListedArrival.Time > 0 || !compact;
        const bool showFlightCards = showDeparture || showArrival;

        const float top = layout.HeaderHeight + 18.f;
        // No ticker here: the headlines box at the bottom takes its room.
        const float screenBottom = layout.Height;
        const float bottom = screenBottom - 32.f;
        const float width = std::max(layout.Width, MinWidth);
        const float scale = layout.Width / width;
        const float left = Margin;
        const float right = width - Margin;
        const float leftEnd = Core::Snap(left + (right - left - Gap) * 0.60f);
        const float rightStart = leftEnd + Gap;
        const float heroBottom = top + HeroHeight;

        Core::PushTransform(D2D1::Matrix3x2F::Scale(scale, scale, {0.f, top}));
        if (showDeparture && showArrival)
        {
            const float arrivalStart = Core::Snap(left + (leftEnd - left - Gap) * 0.67f) + Gap;
            DepartureView({left, top, arrivalStart - Gap, heroBottom});
            ArrivalView({arrivalStart, top, leftEnd, heroBottom});
        }
        else if (showDeparture)
        {
            DepartureView({left, top, leftEnd, heroBottom});
        }
        else if (showArrival)
        {
            ArrivalView({left, top, leftEnd, heroBottom});
        }

        const float mineBottom = MineView({rightStart, top, right, heroBottom});
        const float placesBottom = PlacesView(rightStart, right, mineBottom + Gap);
        const float roadsBottom = RoadsHomeView({rightStart, placesBottom + Gap, right, bottom});
        const float recentTop = roadsBottom > placesBottom + Gap ? roadsBottom + Gap : placesBottom + Gap;
        const bool showHeadlines = Features::News::Headlines::Enabled();
        const bool recentOnLeft = showHeadlines || !showFlightCards || bottom - recentTop < MinRecentFlightsSpace;
        const float hoursTop = showFlightCards ? heroBottom + Gap : top;
        const float minBriefHeight = showHeadlines ? MinHeadlinesSpace : MinRecentFlightsSpace;
        const float maxBriefHeight = showHeadlines ? HeadlinesSpace : RecentFlightsSpace;
        const float briefHeight = std::clamp(bottom - hoursTop - ForecastHeight - 2 * Gap - CompactHoursHeight, minBriefHeight, maxBriefHeight);
        const float weatherBottom = recentOnLeft ? bottom - briefHeight - Gap : bottom;
        const float hoursBottom = HoursView({left, hoursTop, leftEnd, weatherBottom - ForecastHeight - Gap});
        const float forecastTop = hoursBottom + Gap;
        const float forecastBottom = ForecastView({left, forecastTop, leftEnd, forecastTop + ForecastHeight});
        if (showHeadlines)
        {
            const float briefTop = forecastBottom + Gap;
            const float briefBottom = std::min(bottom, briefTop + briefHeight);
            const float recentRight = Core::Snap(left + (leftEnd - left - Gap) * 0.38f);
            TodayView({left, briefTop, recentRight, briefBottom}, !showFlightCards, true);
            HeadlinesView({recentRight + Gap, briefTop, leftEnd, briefBottom});
        }
        else if (recentOnLeft)
            TodayView({left, forecastBottom + Gap, leftEnd, bottom}, !showFlightCards);
        else
            TodayView({rightStart, recentTop, right, bottom});
        Core::PopTransform();

        DrawCredits(Margin, layout.Width - Margin, screenBottom - 11.f);

        Panels::DrawHeader(false);
    }
}
