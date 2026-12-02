#include "Common.hpp"
#include "QuietView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Quiet
{
    static std::wstring DayLabel(double time)
    {
        const LocalDate today = LocalDateOf(Core::g_Status.Now);
        const LocalDate arrival = LocalDateOf(time);
        if (arrival.Key() == today.Key())
            return Lang::T(L"Today", L"Aujourd'hui");
        if (arrival.Key() == LocalDateOf(LocalEpoch(today, 24 * 60)).Key())
            return Lang::T(L"Tomorrow", L"Demain");
        return FormatDateLine(time);
    }

    void ArrivalView(D2D1_RECT_F panel)
    {
        const Style::StyleConfig& style = Style::Style;
        const ListedMovement& next = BoardData::Current().NextListedArrival;
        DrawPanel(panel, Lang::T(L"Next Arrival", L"Prochaine arrivée"), style.Accent);

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        const D2D1_COLOR_F text = Core::Color(style.Text);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        if (next.Time <= 0)
        {
            Core::Text(Font::Flight, Lang::T(L"None Listed", L"Aucune affichée"), left, panel.top + 121.f, soft, Align::Left, right - left);
            return;
        }

        Core::Text(Font::OverText, DayLabel(next.Time), left, panel.top + 74.f, soft, Align::Left, right - left);
        const D2D1_COLOR_F accent = Core::Color(style.Accent);
        const float timeWidth = Core::Text(Font::HeroTime, FormatHHMM(next.Time), left, panel.top + 127.f, accent, Align::Left, right - left).width;
        const bool wide = right - left >= 450.f;
        const float originX = wide ? left + timeWidth + 26.f : left;
        const std::wstring origin = Lang::T(L"From ", L"De ") + next.Place;
        Core::Text(wide ? Font::HeroDestSmall : Font::HeroText, origin, originX, panel.top + (wide ? 122.f : 156.f), text, Align::Left, right - originX);

        const float baseline = wide ? panel.top + 154.f : panel.bottom - 20.f;
        Widgets::Plane({originX + 9.f, baseline - 7.f}, Widgets::PlaneHeading::Descending, 0.58f, accent);
        Core::Text(Font::HeroText, next.Flight, originX + 30.f, baseline, accent, Align::Left, right - originX - 30.f);
    }
}
