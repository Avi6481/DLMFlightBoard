#include "Common.hpp"
#include "QuietView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Quiet
{
    static D2D1_COLOR_F InboundColor(int phase)
    {
        switch (phase)
        {
            case 2:
                return Style::ToneColor(Features::Tone::Info);
            case 3:
                return Style::ToneColor(Features::Tone::Good);
            case 4:
                return Style::ToneColor(Features::Tone::Bad);
            default:
                return Core::Color(Style::Style.TextSoft);
        }
    }

    void DepartureView(D2D1_RECT_F panel)
    {
        const Style::StyleConfig& style = Style::Style;
        const NextFlight& next = BoardData::Current().Next;
        DrawPanel(panel, Lang::T(L"Next Departure", L"Prochain départ"), style.Info, next.Countdown);

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        const float top = panel.top;
        const D2D1_COLOR_F text = Core::Color(style.Text);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);

        if (!next.Valid)
        {
            Core::Text(Font::HeroDestSmall, Lang::T(L"No Departure Listed", L"Aucun départ affiché"), left, top + 121.f, text, Align::Left, right - left);
            Core::Text(Font::HeroText, Lang::T(L"Check with dispatch for flight updates.", L"Consultez la répartition pour les mises à jour."),
                       left, top + 156.f, soft, Align::Left, right - left);
            return;
        }

        const float timeWidth = Core::Text(Font::HeroTime, FormatHHMM(next.EstDep), left, top + 129.f, Core::Color(style.Info)).width;
        const float cityX = left + timeWidth + 24.f;
        const float cityWidth = right - cityX;
        Font cityFont = Font::HeroDest;
        if (Core::TextWidth(cityFont, next.DestCity) > cityWidth)
            cityFont = Core::TextWidth(Font::HeroDestSmall, next.DestCity) <= cityWidth ? Font::HeroDestSmall : Font::Flight;
        Core::Text(cityFont, next.DestCity, cityX, top + 113.f, text, Align::Left, cityWidth);

        std::wstring flight = next.Flight;
        if (!next.Aircraft.empty())
            flight += L"  ·  " + next.Aircraft;
        Core::Text(Font::HeroText, flight, cityX, top + 143.f, soft, Align::Left, cityWidth);

        if (next.SchedDep > 0 && std::abs(next.EstDep - next.SchedDep) >= 60)
        {
            const std::wstring scheduled = Lang::T(L"Scheduled ", L"Prévu à ") + FormatHHMM(next.SchedDep);
            Core::Text(Font::OverText, scheduled, left, top + 154.f, Style::ToneColor(next.TimeTone), Align::Left, timeWidth + 14.f);
        }

        const float baseline = panel.bottom - 20.f;
        if (!next.AircraftText.empty())
        {
            Core::HLine(left, right, panel.bottom - 52.f, Core::Color(style.Border));
            const D2D1_COLOR_F color = InboundColor(next.AircraftPhase);
            Widgets::Plane({left + 9.f, baseline - 7.f}, next.AircraftPhase == 2 ? Widgets::PlaneHeading::Descending : Widgets::PlaneHeading::Level, 0.58f, color);
            Core::Text(Font::HeroText, next.AircraftText, left + 30.f, baseline, color, Align::Left, right - left - 30.f);
        }
        else if (next.EstArr > next.EstDep)
        {
            Core::HLine(left, right, panel.bottom - 52.f, Core::Color(style.Border));
            std::wstring eta = Lang::T(L"Destination ETA ", L"Arrivée à destination vers ") + FormatHHMM(next.EstArr);
            const LocalDate arrival = LocalDateOf(next.EstArr);
            if (arrival.Key() != LocalDateOf(next.EstDep).Key())
                eta += L"  ·  " + FormatDateLine(next.EstArr);
            Core::Text(Font::HeroText, eta, left, baseline, soft, Align::Left, right - left);
        }
    }
}
