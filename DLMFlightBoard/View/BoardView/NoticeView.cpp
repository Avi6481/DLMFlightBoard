#include "Common.hpp"
#include "BoardView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Core/Widget.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Board
{
    static constexpr float CardHeight = 52.f;
    static constexpr float CardGap = 10.f;

    static Animation::TypewriterState s_Notice;

    // ┃ Winter boots are needed past the gate - ask at the desk
    void NoticeView()
    {
        const std::wstring& notice = BoardData::Current().Notice;

        s_Notice.Set(notice, !Core::g_Status.Primed);
        if (notice.empty())
            return;

        const D2D1_RECT_F& board = Style::Layout.Board;
        const D2D1_RECT_F card{board.left + 22, Widgets::ColumnBottom() - CardHeight, board.right - 22, Widgets::ColumnBottom()};
        Widgets::SetColumnBottom(card.top - CardGap);

        Widgets::Card(card, Core::Color(Style::Style.PanelLight), Core::Color(Style::Style.Accent));
        Core::Text(Font::Notice, s_Notice.Visible(), card.left + 22, (card.top + card.bottom) / 2 + 6, Core::Color(Style::Style.TextSoft), Align::Left,
                   card.right - card.left - 40);
    }
}
