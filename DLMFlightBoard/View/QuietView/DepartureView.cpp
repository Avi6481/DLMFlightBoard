#include "Common.hpp"
#include "QuietView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Card/Card.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Quiet
{
    static constexpr float CardHeight = 150.f;
    static constexpr float Pad = 30.f;

    // NEXT DEPARTURE                         IN 1 H 36
    // 13:45  TIMMINS
    // PAG 4311 · Dash 8-300
    float DepartureView(float left, float right, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const NextFlight& next = BoardData::Current().Next;
        const D2D1_RECT_F card{left, top, right, top + CardHeight};
        const float x = card.left + Pad + 4;
        const float r = card.right - Pad;

        Widgets::Card(card, Core::Color(S.Panel), Core::Color(S.Accent));
        Core::Text(Font::HeroLabel, Lang::T(L"NEXT DEPARTURE", L"PROCHAIN DÉPART"), x, card.top + 40, Core::Color(S.TextDisabled), Align::Left, 0.f, 3.f);

        if (!next.Valid)
        {
            Core::Text(Font::HeroText, Lang::T(L"The next departure shows here as soon as FlightAware lists it.",
                                               L"Le prochain départ s'affiche ici dès que FlightAware l'annonce."),
                       x, card.top + 96, Core::Color(S.TextSoft), Align::Left, r - x);
            return card.bottom;
        }

        Core::Text(Font::HeroCount, next.LaterDay ? next.DayLabel : next.Countdown, r, card.top + 40, Core::Color(S.TextSoft), Align::Right, 0.f, 2.f);
        const float timeWidth = Core::Text(Font::HeroDest, FormatHHMM(next.EstDep), x - 2, card.top + 100, Core::Color(S.Text)).width;
        const float cityX = x + timeWidth + 26;
        Core::Text(next.DestCity.size() > 14 ? Font::Place : Font::HeroDestSmall, next.DestCity, cityX, card.top + 98, Core::Color(S.Text), Align::Left, r - cityX, 1.f);
        Core::Text(Font::HeroText, next.Flight + (next.Aircraft.empty() ? L"" : L"  ·  " + next.Aircraft), x, card.top + 132, Core::Color(S.TextSoft), Align::Left, r - x);
        return card.bottom;
    }
}
