#include "Common.hpp"
#include "BoardView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Board
{
    static constexpr float RowHeight = 44.f;
    static constexpr float GapBelow = 18.f;

    // "arrived about 10:22", "left 07:24"
    static std::wstring WhenText(const TodayItem& item)
    {
        const wchar_t* verb;
        if (item.Arrival)
            verb = item.Estimated ? Lang::T(L"arrived about ", L"arrivé vers ") : Lang::T(L"landed ", L"posé à ");
        else
            verb = item.Estimated ? Lang::T(L"left about ", L"parti vers ") : Lang::T(L"left ", L"parti à ");

        return verb + FormatHHMM(item.Time);
    }

    // TODAY ─────────────────────────────────────────────────
    // ✈ PAG 4330   from North Bay                 arrived about 10:22
    void TodayView()
    {
        const Style::StyleConfig& S = Style::Style;
        const std::vector<TodayItem>& today = BoardData::Current().Today;

        const size_t fit = Widgets::RowsThatFit(RowHeight, Widgets::g_BreakStyle.Height);
        if (fit == 0)
            return;

        Widgets::Break(Lang::T(L"TODAY", L"AUJOURD'HUI"));

        if (today.empty())
        {
            const Widgets::WidgetData row = Widgets::Begin(48);
            Core::Text(Font::OverText, Lang::T(L"Nothing has landed or left yet today.", L"Rien n'a encore atterri ni décollé aujourd'hui."), row.X + 4, row.Y + 28,
                       Core::Color(S.TextDisabled), Align::Left, row.Width);
            return;
        }

        const size_t count = std::min(fit, today.size());
        for (size_t i = 0; i < count; ++i)
        {
            const TodayItem& item = today[i];
            const Widgets::WidgetData row = Widgets::Begin(RowHeight);
            const float baseline = row.Y + 28;

            Widgets::Plane({row.X + 14, row.Y + 22}, item.Arrival ? Widgets::PlaneHeading::Descending : Widgets::PlaneHeading::Climbing, 0.5f, Core::Color(S.TextSoft));
            Core::Text(Font::OverTitle, item.Flight, row.X + 36, baseline, Core::Color(S.Text), Align::Left, row.Width * 0.2f);
            Core::Text(Font::OverText, (item.Arrival ? Lang::T(L"from ", L"de ") : Lang::T(L"to ", L"vers ")) + item.Place, row.X + row.Width * 0.24f, baseline,
                       Core::Color(S.TextSoft), Align::Left, row.Width * 0.38f);
            Core::Text(Font::OverText, WhenText(item), row.Right() - 4, baseline, Core::Color(S.TextSoft), Align::Right);
            Core::HLine(row.X, row.Right(), row.Bottom() - 1, Core::Color(S.Border, 0.5f));
        }

        Widgets::Space(GapBelow);
    }
}
