#include "Common.hpp"
#include "BoardView.h"

#include "UI/Panels/Background/Background.h"
#include "UI/Style/Layout.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/FlightRow/FlightRow.h"

using namespace UI;

namespace View::Board
{
    void View()
    {
        const D2D1_RECT_F& board = Style::Layout.Board;
        const float padding = Style::Layout.Padding;

        Panels::DrawBoardBackground();
        Widgets::BeginColumn(board.left + padding, board.right - padding, board.top + 16, board.bottom - 14);

        // Pinned to the bottom first, so the lists above know how much room is left.
        NoticeView();
        WeatherView();

        AlertView();
        const std::string_view featuredDeparture = FlightFocusView();
        OtherInboundView();
        LaterTodayView(featuredDeparture);
        TodayView();
        ComingUpView();
        OverheadView();
    }

    void Reset()
    {
        Widgets::ResetFlightRows();
        ResetFlightFocus();
        ResetOverhead();
    }
}
