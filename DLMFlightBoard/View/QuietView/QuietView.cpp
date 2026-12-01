#include "Common.hpp"
#include "QuietView.h"

#include "UI/Core/Draw.h"
#include "UI/Panels/Header/Header.h"
#include "UI/Panels/Ticker/Ticker.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"

using namespace UI;

namespace View::Quiet
{
    static constexpr float Margin = 64.f;     // content from the screen edges
    static constexpr float TopGap = 56.f;     // under the header
    static constexpr float ColumnGap = 72.f;  // between the weather and the flights
    static constexpr float LeftShare = 0.58f; // of the width, for the weather
    static constexpr float SectionGap = 40.f;
    static constexpr float CreditsGap = 22.f; // credits above the ticker

    void View()
    {
        const Style::LayoutConfig& layout = Style::Layout;
        const Style::StyleConfig& S = Style::Style;

        const float top = layout.HeaderHeight + TopGap;
        const float bottom = layout.Ticker.top > 0 ? layout.Ticker.top : layout.Height;
        const float left = Margin;
        const float right = layout.Width - Margin;
        const float split = Core::Snap(left + (right - left) * LeftShare);

        // Left: the weather at the mine, then the forecast.
        float y = MineView(left, split - ColumnGap / 2, top);
        y = ForecastView(left, split - ColumnGap / 2, y + SectionGap);
        HoursView(left, split - ColumnGap / 2, y + SectionGap);

        Core::VLine(split, top, bottom - SectionGap, Core::Color(S.Border, 0.5f));

        // Right: the next departure, what came and went today, the weather where people are going.
        y = DepartureView(split + ColumnGap / 2, right, top);
        y = TodayView(split + ColumnGap / 2, right, y + SectionGap);
        PlacesView(split + ColumnGap / 2, right, y + SectionGap);

        CreditsView(left, right, bottom - CreditsGap);

        Panels::DrawTicker();
        Panels::DrawHeader();
    }
}
