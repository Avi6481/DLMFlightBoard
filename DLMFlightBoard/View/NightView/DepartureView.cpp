#include "Common.hpp"
#include "NightView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Card/Card.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Night
{
    static constexpr float CardWidth = 760.f;
    static constexpr float CardHeight = 136.f;

    // NEXT DEPARTURE                                    TOMORROW
    // 07:05  TIMMINS
    // PAG 4101 · Dash 8-300
    static void DrawNext(const NextFlight& next, float left, float right, float top, float brightness)
    {
        const Style::StyleConfig& S = Style::Style;

        Core::Text(Font::HeroCount, next.LaterDay ? next.DayLabel : next.Countdown, right, top + 36, Core::Color(S.TextSoft, brightness), Align::Right, 0.f, 2.f);

        const float timeWidth = Core::Text(Font::HeroDest, FormatHHMM(next.EstDep), left - 2, top + 92, Core::Color(S.Text, brightness)).width;
        const float cityX = left + timeWidth + 26;
        Core::Text(next.DestCity.size() > 18 ? Font::Place : Font::HeroDestSmall, next.DestCity, cityX, top + 90, Core::Color(S.Text, brightness), Align::Left, right - cityX, 1.f);

        const std::wstring flight = next.Flight + (next.Aircraft.empty() ? L"" : L"  ·  " + next.Aircraft);
        Core::Text(Font::HeroText, flight, left, top + 120, Core::Color(S.TextSoft, brightness), Align::Left, right - left);
    }

    // LAST FLIGHT TODAY
    // 19:39  TO TIMMINS
    // PAG 4141 · left
    static void DrawLast(const TodayItem* last, float left, float right, float top, float brightness)
    {
        const Style::StyleConfig& S = Style::Style;

        if (!last)
        {
            Core::Text(Font::HeroDestSmall, Lang::T(L"No flights today", L"Aucun vol aujourd'hui"), left, top + 90, Core::Color(S.Text, brightness));
            return;
        }

        const wchar_t* what;
        if (last->Arrival)
            what = last->Estimated ? Lang::T(L"arrived about", L"arrivé vers") : Lang::T(L"landed", L"posé");
        else
            what = last->Estimated ? Lang::T(L"left about", L"parti vers") : Lang::T(L"left", L"parti");

        const float timeWidth = Core::Text(Font::HeroDest, FormatHHMM(last->Time), left - 2, top + 92, Core::Color(S.Text, brightness)).width;
        const float placeX = left + timeWidth + 26;
        Core::Text(Font::HeroDestSmall, Lang::Upper((last->Arrival ? Lang::T(L"from ", L"de ") : Lang::T(L"to ", L"vers ")) + last->Place), placeX, top + 90,
                   Core::Color(S.Text, brightness), Align::Left, right - placeX, 1.f);
        Core::Text(Font::HeroText, last->Flight + L"  ·  " + what, left, top + 120, Core::Color(S.TextSoft, brightness), Align::Left, right - left);
    }

    float DepartureView(float centerX, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const ViewModel& board = BoardData::Current();
        const float brightness = S.NightBrightness;

        const D2D1_RECT_F card{centerX - CardWidth / 2, top, centerX + CardWidth / 2, top + CardHeight};
        const float left = card.left + 34;
        const float right = card.right - 30;
        const bool hasNext = board.Next.Valid;

        Widgets::Card(card, Core::Color(S.Panel), Core::Color(S.Accent), brightness);
        Core::Text(Font::HeroLabel, hasNext ? Lang::T(L"NEXT DEPARTURE", L"PROCHAIN DÉPART") : Lang::T(L"LAST FLIGHT TODAY", L"DERNIER VOL AUJOURD'HUI"), left, card.top + 36,
                   Core::Color(S.TextDisabled, brightness), Align::Left, 0.f, 3.f);

        if (hasNext)
            DrawNext(board.Next, left, right, card.top, brightness);
        else
            DrawLast(board.Today.empty() ? nullptr : &board.Today[0], left, right, card.top, brightness);

        return card.bottom;
    }
}
