#include "Common.hpp"
#include "BoardView.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Core/Widget.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Board
{
    static constexpr size_t MaxRows = 6;
    static constexpr float GapBelow = 18.f;

    // COMING UP ─────────────────────── DEPARTURES FROM DETOUR LAKE
    // MONDAY      13:35    PAG 4311    Timmins → Toronto
    void ComingUpView()
    {
        const Style::StyleConfig& S = Style::Style;
        const auto& upcoming = BoardData::Current().Upcoming;
        const float rowHeight = Style::Layout.ListRowHeight;

        // What's coming on the next days, in whatever room is left.
        const size_t fit = Widgets::RowsThatFit(rowHeight, Widgets::g_BreakStyle.Height);
        if (upcoming.empty() || fit == 0)
            return;

        const Config::Airport* home = Config::g_Settings.Home();
        Widgets::Break(Lang::T(L"COMING UP", L"À VENIR"), Lang::T(L"DEPARTURES FROM ", L"DÉPARTS DE ") + (home ? home->City : std::wstring()));

        const size_t count = std::min(upcoming.size(), std::min(fit, MaxRows));
        for (size_t i = 0; i < count; ++i)
        {
            const auto& flight = upcoming[i];
            const Widgets::WidgetData row = Widgets::Begin(rowHeight);
            const float baseline = row.Y + 29;

            Core::Text(Font::OverText, flight.Day, row.X + 4, baseline, Core::Color(S.TextDisabled), Align::Left, row.Width * 0.2f, 1.5f);
            Core::Text(Font::OverTitle, FormatHHMM(flight.Dep), row.X + row.Width * 0.21f, baseline, Core::Color(S.Text));
            Core::Text(Font::OverText, flight.Flight, row.X + row.Width * 0.32f, baseline, Core::Color(S.TextSoft));
            Core::Text(Font::OverTitle, flight.Dest, row.X + row.Width * 0.47f, baseline, Core::Color(S.Text), Align::Left, row.Width * 0.53f);
            Core::HLine(row.X, row.Right(), row.Bottom() - 1, Core::Color(S.Border, 0.5f));
        }

        Widgets::Space(GapBelow);
    }
}
