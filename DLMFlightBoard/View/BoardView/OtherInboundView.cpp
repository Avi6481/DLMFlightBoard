#include "Common.hpp"
#include "BoardView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/FlightFeatures/Tracker/FlightText.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Board
{
    static constexpr float RowHeight = 40.f;
    static constexpr size_t MaxFlights = 3; // counting the one on the main card

    // ✈ PAG 4140   also on its way from Timmins            lands 18:44 · 12 MIN
    void OtherInboundView()
    {
        const Style::StyleConfig& S = Style::Style;
        const ViewModel& board = BoardData::Current();

        for (size_t i = 1; i < board.Inbound.size() && i < MaxFlights; ++i)
        {
            if (Widgets::Remaining() < RowHeight)
                break;
            const InboundInfo& flight = board.Inbound[i];
            if (flight.Stage == 3)
                continue; // already arrived

            const Widgets::WidgetData row = Widgets::Begin(RowHeight);
            const float baseline = Core::Snap(row.Y) + 22;
            const int minutes = static_cast<int>(std::ceil(std::max(0.0, (flight.Eta - Core::g_Status.Now) / 60.0)));

            Widgets::Plane({row.X + 14, baseline - 6}, Widgets::PlaneHeading::Descending, 0.5f, Core::Color(S.Accent));
            Core::Text(Font::OverTitle, flight.Flight, row.X + 36, baseline, Core::Color(S.Text));
            Core::Text(Font::OverText, Lang::T(L"also on its way from ", L"aussi en route de ") + TitleCase(flight.FromCity), row.X + 150, baseline,
                       Core::Color(S.TextSoft), Align::Left, row.Width - 330);
            Core::Text(Font::OverText, Lang::T(L"lands ", L"atterrit ") + FormatHHMM(flight.Eta) + L"  ·  " + std::to_wstring(minutes) + L" MIN", row.Right() - 4, baseline,
                       Core::Color(S.Text), Align::Right);
            Core::HLine(row.X, row.Right(), baseline + 16, Core::Color(S.Border, 0.5f));
        }
    }
}
