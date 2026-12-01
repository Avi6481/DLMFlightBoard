#include "Common.hpp"
#include "QuietView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Quiet
{
    static constexpr size_t MaxRows = 3;
    static constexpr float BreakBaseline = 14.f;
    static constexpr float FirstRow = 52.f;
    static constexpr float RowHeight = 38.f;
    static constexpr float PlaceX = 170.f; // from the left edge

    // TODAY ──────────────────────────────
    // ✈ PAG 4330   from North Bay        arrived about 10:22
    float TodayView(float left, float right, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const std::vector<TodayItem>& today = BoardData::Current().Today;

        Widgets::Break(Lang::T(L"TODAY", L"AUJOURD'HUI"), left, right, top + BreakBaseline);
        if (today.empty())
        {
            Core::Text(Font::HeroText, Lang::T(L"Nothing has landed or left yet today.", L"Rien n'a encore atterri ni décollé aujourd'hui."), left, top + FirstRow,
                       Core::Color(S.TextSoft), Align::Left, right - left);
            return top + FirstRow + 10;
        }

        float baseline = top + FirstRow;
        for (size_t i = 0; i < std::min(today.size(), MaxRows); ++i)
        {
            const TodayItem& item = today[i];
            Widgets::Plane({left + 10, baseline - 7}, item.Arrival ? Widgets::PlaneHeading::Descending : Widgets::PlaneHeading::Climbing, 0.55f, Core::Color(S.TextSoft));
            Core::Text(Font::Flight, item.Flight, left + 32, baseline, Core::Color(S.Text));
            Core::Text(Font::HeroText, (item.Arrival ? Lang::T(L"from ", L"de ") : Lang::T(L"to ", L"vers ")) + item.Place, left + PlaceX, baseline, Core::Color(S.TextSoft));

            const wchar_t* what = item.Arrival ? (item.Estimated ? Lang::T(L"arrived about ", L"arrivé vers ") : Lang::T(L"landed ", L"posé à "))
                                               : (item.Estimated ? Lang::T(L"left about ", L"parti vers ") : Lang::T(L"left ", L"parti à "));
            Core::Text(Font::HeroText, what + FormatHHMM(item.Time), right, baseline, Core::Color(S.TextSoft), Align::Right);
            baseline += RowHeight;
        }
        return baseline - RowHeight + 10;
    }
}
