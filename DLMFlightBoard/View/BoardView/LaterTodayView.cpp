#include "Common.hpp"
#include "BoardView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/FlightRow/FlightRow.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Board
{
    static constexpr float HeaderHeight = 34.f;
    static constexpr float GapBelow = 18.f;

    static float s_ListTop = 0.f; // glides when the sections above change height

    static void DrawHeader(float top)
    {
        const Widgets::FlightRowColumns columns = Widgets::GetFlightRowColumns();
        const D2D1_COLOR_F color = Core::Color(Style::Style.TextDisabled);
        const float baseline = top + 20;

        Widgets::Break(Lang::T(L"LATER TODAY", L"PLUS TARD AUJOURD'HUI"), Widgets::ColumnLeft() + 4, columns.Sched - 8, baseline);
        Core::Text(Font::Colhead, Lang::T(L"SCHED", L"PRÉVU"), columns.Sched, baseline, color, Align::Left, 0.f, 2.f);
        Core::Text(Font::Colhead, Lang::T(L"EST", L"ESTIMÉ"), columns.Est, baseline, color, Align::Left, 0.f, 2.f);
        Core::Text(Font::Colhead, Lang::T(L"STATUS", L"STATUT"), columns.Status, baseline, color, Align::Left, 0.f, 2.f);
    }

    // LATER TODAY ───────────────────────────  SCHED    EST     STATUS
    // PAG 4331     NORTH BAY → TORONTO         15:05    15:05   [ ON TIME ]
    // Dash 8-300   Inbound PAG 4330 has arrived         ON TIME · IN 25 MIN
    void LaterTodayView()
    {
        const D2D1_RECT_F& board = Style::Layout.Board;
        const float rowHeight = Widgets::g_FlightRowStyle.Height;

        // Departures still to come that schedule.json lists.
        std::vector<const BoardRow*> later;
        for (const BoardRow& row : BoardData::Current().Departures)
            if (!row.Done && !row.Unscheduled)
                later.push_back(&row);

        const size_t show = std::min(later.size(), Widgets::RowsThatFit(rowHeight, HeaderHeight));
        const float listTop = Widgets::Cursor() + HeaderHeight;
        s_ListTop = Core::g_Status.Primed ? Animation::Ease(s_ListTop, listTop, Animation::g_AnimationStyle.RowGlide) : listTop;

        Widgets::BeginFlightRows();
        for (size_t i = 0; i < show; ++i)
            Widgets::FlightRow(*later[i], i * rowHeight);
        Widgets::EndFlightRows();

        if (show == 0 && !Widgets::HasFlightRows())
            return;

        DrawHeader(Core::Snap(s_ListTop - HeaderHeight));

        Core::PushClip({board.left + 1, s_ListTop, board.right, Widgets::ColumnBottom()});
        Widgets::DrawFlightRows(s_ListTop);
        Core::PopClip();

        Widgets::SetCursor(listTop + show * rowHeight + GapBelow);
    }
}
