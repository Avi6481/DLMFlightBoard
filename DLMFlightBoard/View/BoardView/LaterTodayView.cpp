#include "Common.hpp"
#include "BoardView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"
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
        const Style::StyleConfig& style = Style::Style;
        const Widgets::FlightRowColumns columns = Widgets::GetFlightRowColumns();
        const D2D1_COLOR_F color = Core::Color(style.TextSoft);
        const float left = Widgets::ColumnLeft();
        const float right = Widgets::ColumnRight();
        const float bottom = top + HeaderHeight;
        const float baseline = top + 23.f;

        Core::RectFilled({left, top, right, bottom}, Core::Color(style.PanelLight));
        Core::RectFilled({left, top, right, bottom}, Core::Color(style.Info, 0.10f));
        Core::RectFilled({left, top, left + 3.f, bottom}, Core::Color(style.Info));
        Core::HLine(left, right, bottom, Core::Color(style.Border));
        Core::Text(Font::OverTitle, Lang::T(L"Today's Departures", L"Départs du jour"), left + 12.f, baseline,
                   Core::Color(style.Text), Align::Left, columns.Sched - left - 22.f);
        Core::Text(Font::Colhead, Lang::T(L"Scheduled", L"Prévu"), columns.Sched, baseline, color, Align::Left, columns.Est - columns.Sched - 6.f);
        Core::Text(Font::Colhead, Lang::T(L"Estimated", L"Estimé"), columns.Est, baseline, color, Align::Left, columns.Status - columns.Est - 6.f);
        Core::Text(Font::Colhead, Lang::T(L"Status", L"Statut"), columns.Status, baseline, color);
    }

    // LATER TODAY ───────────────────────────  SCHED    EST     STATUS
    // PAG 4331     NORTH BAY → TORONTO         15:05    15:05   [ ON TIME ]
    // Dash 8-300   Inbound PAG 4330 has arrived         ON TIME · IN 25 MIN
    void LaterTodayView(std::string_view featuredDeparture)
    {
        const D2D1_RECT_F& board = Style::Layout.Board;
        const float rowHeight = Widgets::g_FlightRowStyle.Height;

        const ViewModel& model = BoardData::Current();
        // The main card already has everything about its departure.
        std::vector<const BoardRow*> later;
        for (const BoardRow& row : model.Departures)
            if (!row.Done && !row.Unscheduled && row.Key != featuredDeparture)
                later.push_back(&row);

        const size_t show = std::min(later.size(), Widgets::RowsThatFit(rowHeight, HeaderHeight));
        const float listTop = Widgets::Cursor() + HeaderHeight;
        s_ListTop = Core::g_Status.Primed ? Animation::Ease(s_ListTop, listTop, Animation::g_AnimationStyle.RowGlide) : listTop;

        Widgets::BeginFlightRows();
        for (size_t i = 0; i < show; ++i)
            Widgets::FlightRow(*later[i], static_cast<float>(i) * rowHeight, model.Next.Valid && later[i]->Key == model.Next.Key);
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
