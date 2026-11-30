#include "Common.hpp"
#include "BoardView.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/FlightFeatures/Tracker/FlightText.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Board
{
    // A row remembers itself between frames, so it can glide to a new place and fade in and out.
    struct RowState
    {
        OverheadItem Item;
        float Y = 0.f;
        float Alpha = 0.f;
        bool Alive = false;
        bool Init = false;
    };

    static std::unordered_map<std::string, RowState> s_Rows;
    static float s_Top = 0.f;
    static bool s_Primed = false;

    void ResetOverhead()
    {
        s_Rows.clear();
        s_Primed = false;
    }

    static void Update(const std::vector<OverheadItem>& overhead, size_t show, float rowHeight)
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const float headerHeight = Widgets::g_BreakStyle.Height;

        for (auto& [hex, row] : s_Rows)
            row.Alive = false;

        for (size_t i = 0; i < show; ++i)
        {
            RowState& row = s_Rows[overhead[i].Hex];
            const float y = headerHeight + i * rowHeight;
            if (!row.Init)
            {
                row.Init = true;
                row.Y = y;
                row.Alpha = s_Primed ? 0.f : 1.f;
            }
            row.Item = overhead[i];
            row.Alive = true;
            row.Y = Animation::Ease(row.Y, y, motion.RowGlide);
            row.Alpha = Animation::Ease(row.Alpha, 1.f, motion.RowFade);
        }

        for (auto it = s_Rows.begin(); it != s_Rows.end();)
        {
            RowState& row = it->second;
            if (!row.Alive)
            {
                row.Alpha = Animation::Ease(row.Alpha, 0.f, motion.RowFade);
                if (row.Alpha < 0.01f)
                {
                    it = s_Rows.erase(it);
                    continue;
                }
            }
            ++it;
        }
    }

    // ✈ Air Canada 870     Toronto → Winnipeg          36,000 FT · 42 NM NW
    static void DrawRow(const RowState& row, float top, float rowHeight)
    {
        const Style::StyleConfig& S = Style::Style;
        const OverheadItem& item = row.Item;
        const float left = Widgets::ColumnLeft();
        const float right = Widgets::ColumnRight();
        const float width = right - left;
        const float y = Core::Snap(top + row.Y);
        const float alpha = row.Alpha;

        const std::string digits = item.Callsign.substr(std::min<size_t>(3, item.Callsign.size()));
        const std::wstring title = item.Airline.empty() ? FormatIdent(item.Callsign) : item.Airline + L" " + Widen(digits);
        const std::wstring where = FormatAltitude(item.AltFt) + L"  ·  " + std::to_wstring(static_cast<int>(std::lround(item.DistNm))) + L" NM " + item.Dir;

        Widgets::Plane({left + 14, y + 23}, Widgets::PlaneHeading::Climbing, 0.5f, Core::Color(S.TextDisabled), false, false, alpha);
        Core::Text(Font::OverTitle, title, left + 34, y + 29, Core::Color(S.Text, alpha), Align::Left, width * 0.36f);
        Core::Text(Font::OverText, item.Route.empty() ? item.Type : item.Route, left + width * 0.42f, y + 29, Core::Color(S.TextSoft, alpha), Align::Left, width * 0.34f);
        Core::Text(Font::OverText, where, right - 4, y + 29, Core::Color(S.TextDisabled, alpha), Align::Right);
        Core::HLine(left, right, y + rowHeight - 1, Core::Color(S.Border, 0.5f * alpha));
    }

    // OVERHEAD NOW ─────────────────────── LIVE · WITHIN 150 NM
    // Real airliners passing over, filling the space that's left.
    void OverheadView()
    {
        const Config::Settings& settings = Config::g_Settings;
        if (!settings.ShowOtherTraffic)
            return;

        const std::vector<OverheadItem>& overhead = BoardData::Current().Overhead;
        const D2D1_RECT_F& board = Style::Layout.Board;
        const float rowHeight = Style::Layout.ListRowHeight;
        const float left = Widgets::ColumnLeft();
        const float right = Widgets::ColumnRight();
        const std::wstring radius = std::to_wstring(static_cast<int>(settings.OverheadNm));

        const size_t fit = Widgets::RowsThatFit(rowHeight, Widgets::g_BreakStyle.Height);
        s_Top = s_Primed ? Animation::Ease(s_Top, Widgets::Cursor(), Animation::g_AnimationStyle.RowGlide) : Widgets::Cursor();

        Update(overhead, std::min(fit, overhead.size()), rowHeight);
        s_Primed = true;
        if (fit == 0)
            return;

        const float top = Core::Snap(s_Top);
        Widgets::Break(Lang::T(L"OVERHEAD NOW", L"EN SURVOL"), left + 4, right - 4, top + 20, Lang::T(L"LIVE  ·  WITHIN ", L"EN DIRECT  ·  RAYON DE ") + radius + L" NM");

        if (s_Rows.empty())
        {
            Core::Text(Font::OverText,
                       Lang::T(L"Quiet skies right now — aircraft passing within ", L"Ciel calme pour l'instant — les avions à moins de ") + radius +
                           Lang::T(L" NM show up here", L" NM s'affichent ici"),
                       left + 4, top + 64, Core::Color(Style::Style.TextDisabled), Align::Left, right - left);
            return;
        }

        Core::PushClip({board.left, top + 32, board.right, Widgets::ColumnBottom()});
        for (const auto& [hex, row] : s_Rows)
            DrawRow(row, top, rowHeight);
        Core::PopClip();
    }
}
