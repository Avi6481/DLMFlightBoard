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
    static constexpr float RowHeight = 36.f; // smaller than today's rows: these are days away
    static constexpr float RowBaseline = 23.f;
    static constexpr float GapBelow = 18.f;

    // COMING UP ─────────────────────── DEPARTURES FROM DETOUR LAKE
    // MONDAY      13:35    PAG 4311    Timmins → Toronto
    void ComingUpView()
    {
        const Style::StyleConfig& S = Style::Style;
        const auto& upcoming = BoardData::Current().Upcoming;
        // What's coming on the next days, in whatever room is left.
        const size_t fit = Widgets::RowsThatFit(RowHeight, Widgets::g_BreakStyle.Height);
        if (upcoming.empty() || fit == 0)
            return;

        const Config::Airport* home = Config::g_Settings.Home();
        Widgets::Break(Lang::T(L"COMING UP", L"À VENIR"), Lang::T(L"DEPARTURES FROM ", L"DÉPARTS DE ") + (home ? home->City : std::wstring()));

        const size_t count = std::min(upcoming.size(), std::min(fit, MaxRows));
        for (size_t i = 0; i < count; ++i)
        {
            const auto& flight = upcoming[i];
            const Widgets::WidgetData row = Widgets::Begin(RowHeight);
            const float x = row.X + Widgets::g_BreakStyle.Inset;
            const float baseline = row.Y + RowBaseline;

            Core::Text(Font::Colhead, flight.Day, x, baseline, Core::Color(S.TextDisabled), Align::Left, row.Width * 0.18f, 1.5f);
            Core::Text(Font::OverText, FormatHHMM(flight.Dep), x + row.Width * 0.19f, baseline, Core::Color(S.Text));
            Core::Text(Font::Foot, flight.Flight, x + row.Width * 0.29f, baseline, Core::Color(S.TextSoft));
            Core::Text(Font::OverText, flight.Dest, x + row.Width * 0.42f, baseline, Core::Color(S.Text), Align::Left, row.Width * 0.56f);
            if (i + 1 < count)
                Core::HLine(x, row.Right() - Widgets::g_BreakStyle.Inset, row.Bottom() - 1, Core::Color(S.Border, 0.35f));
        }

        Widgets::Space(GapBelow);
    }
}
