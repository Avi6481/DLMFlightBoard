#include "Common.hpp"
#include "FlightRow.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Highlight/Highlight.h"
#include "UI/Widgets/Pill/Pill.h"
#include "UI/Widgets/Progress/Progress.h"

namespace UI::Widgets
{
    using Features::Tone;
    using Features::Flights::BoardRow;

    static constexpr float TwoPi = 6.2831853f;
    static constexpr Font RowFont = Font::Place; // flight number and times, the same size as the destination
    static constexpr float HighlightPadX = 12.f;
    static constexpr float HighlightPadY = 5.f;
    static constexpr float PillHeight = 24.f;
    static constexpr float PillAboveBaseline = 19.f; // its top, above the top line's baseline

    struct RowState
    {
        BoardRow Row;
        float Y = 0.f;
        float TargetY = 0.f;
        float Alpha = 0.f;
        float Rise = 0.f;
        bool Alive = false;
        bool Init = false;
        bool NextDeparture = false;
        float Highlight = 0.f;

        D2D1_COLOR_F StatusColor{};
        D2D1_COLOR_F EstColor{};
        std::wstring PreviousStatus;
        std::wstring PreviousEst;
        float StatusMix = 1.f;
        float EstMix = 1.f;

        Animation::TypewriterState Delta;
        float Progress = -1.f;
        float Phase = 0.f; // each row breathes on its own phase
    };

    static std::unordered_map<std::string, RowState> s_Rows;

    FlightRowColumns GetFlightRowColumns()
    {
        const D2D1_RECT_F& board = Style::Layout.Board;
        const float left = board.left + g_FlightRowStyle.LeftInset;
        const float right = board.right - g_FlightRowStyle.RightInset;
        const float width = right - left;

        FlightRowColumns columns;
        columns.Flight = left;
        columns.Place = left + width * 0.245f;
        columns.PlaceWidth = width * 0.32f;
        columns.Sched = left + width * 0.585f;
        columns.Est = left + width * 0.70f;
        columns.Status = left + width * 0.815f;
        columns.Right = right;
        return columns;
    }

    void BeginFlightRows()
    {
        for (auto& [key, state] : s_Rows)
            state.Alive = false;
    }

    void FlightRow(const BoardRow& row, float y, bool nextDeparture)
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const bool primed = Core::g_Status.Primed;
        const bool languageSwitched = Core::g_Status.LanguageSwitched;

        RowState& state = s_Rows[row.Key];
        if (!state.Init)
        {
            state.Init = true;
            state.Y = y;
            state.Alpha = primed ? 0.f : 1.f;
            state.Rise = primed ? motion.EntranceRise : 0.f;
            state.Highlight = !primed && nextDeparture ? 1.f : 0.f;
            state.StatusColor = Style::ToneColor(row.StatusTone);
            state.EstColor = Style::ToneColor(row.EstTone);
            state.Progress = static_cast<float>(row.Progress);
            state.Phase = Animation::Hash01(row.Key) * TwoPi;
            state.Delta.Set(row.Delta, !primed);
        }
        else
        {
            if (row.Status != state.Row.Status && !languageSwitched)
            {
                state.PreviousStatus = state.Row.Status;
                state.StatusMix = 0.f;
            }
            if (row.Est != state.Row.Est)
            {
                state.PreviousEst = state.Row.Est;
                state.EstMix = 0.f;
            }
            state.Delta.Set(row.Delta, languageSwitched);
        }

        state.Row = row;
        state.NextDeparture = nextDeparture;
        state.TargetY = y;
        state.Alive = true;
    }

    void EndFlightRows()
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;

        for (auto it = s_Rows.begin(); it != s_Rows.end();)
        {
            RowState& state = it->second;
            if (state.Alive)
            {
                state.Y = Animation::Ease(state.Y, state.TargetY, motion.RowGlide);
                state.Alpha = Animation::Ease(state.Alpha, 1.f, motion.RowFade);
                state.Rise = Animation::Ease(state.Rise, 0.f, motion.RowFade);
                state.Highlight = Animation::Ease(state.Highlight, state.NextDeparture ? 1.f : 0.f, motion.HighlightGlide);
                state.StatusColor = Animation::EaseColor(state.StatusColor, Style::ToneColor(state.Row.StatusTone), motion.ToneFade);
                state.EstColor = Animation::EaseColor(state.EstColor, Style::ToneColor(state.Row.EstTone), motion.ToneFade);
                state.StatusMix = Animation::Ease(state.StatusMix, 1.f, motion.TextFade);
                state.EstMix = Animation::Ease(state.EstMix, 1.f, motion.TextFade);

                if (state.Row.Progress < 0)
                    state.Progress = -1.f;
                else if (state.Progress < 0)
                    state.Progress = static_cast<float>(state.Row.Progress);
                else
                    state.Progress = Animation::Ease(state.Progress, static_cast<float>(state.Row.Progress), motion.Progress);
            }
            else
            {
                state.Alpha = Animation::Ease(state.Alpha, 0.f, motion.RowFade);
                if (state.Alpha < 0.01f || !Core::g_Status.Primed)
                {
                    it = s_Rows.erase(it);
                    continue;
                }
            }
            ++it;
        }
    }

    bool HasFlightRows()
    {
        return !s_Rows.empty();
    }

    static void DrawRow(const RowState& state, float top)
    {
        const FlightRowStyle& S = g_FlightRowStyle;
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const FlightRowColumns columns = GetFlightRowColumns();
        const BoardRow& row = state.Row;

        const float alpha = state.Alpha;
        const float y = Core::Snap(top + state.Y + state.Rise);
        const float line1 = y + S.Height * 0.434f;
        const float line2 = y + S.Height * 0.763f;
        const float flightWidth = columns.Place - columns.Flight - 10.f;

        // The highlight leaves room around the text and the status pill.
        const float left = columns.Flight - HighlightPadX;
        const float right = columns.Right + HighlightPadX;
        if (state.Highlight > 0.01f)
        {
            const D2D1_RECT_F highlight{Core::Snap(left), Core::Snap(y + HighlightPadY), Core::Snap(right), Core::Snap(y + S.Height - HighlightPadY)};
            const float highlightAlpha = state.Highlight * alpha;
            Highlight(highlight, highlightAlpha);
            LeftAccent(highlight, g_HighlightStyle.Rounding, g_CardStyle.AccentBar, Style::ToneColor(Tone::Info, highlightAlpha));
        }
        Core::HLine(left, right, y + S.Height - 1, Core::Color(S.Line, 0.5f * alpha));

        if (row.Live)
        {
            const float breath = 0.7f + 0.3f * Animation::Wave(state.Phase);
            const D2D1_POINT_2F dot{Style::Layout.Board.left + S.LiveDotX, line1 - 9};
            Core::CircleFilled(dot, 7.5f, Core::Color(S.Live, 0.12f * breath * alpha));
            Core::CircleFilled(dot, 3.5f, Core::Color(S.Live, breath * alpha));
        }

        // flight + aircraft
        Core::Text(RowFont, row.Flight, columns.Flight, line1, Core::Color(row.Unscheduled ? S.Unscheduled : S.Text, alpha), Align::Left, flightWidth, 0.5f);
        Core::Text(Font::Sub, row.Sub, columns.Flight, line2, Core::Color(S.TextSoft, alpha), Align::Left, flightWidth);

        // where to, and under it either how far along it is or a line about its aircraft
        const Font placeFont = Core::TextWidth(Font::Place, row.Place, 1.f) > columns.PlaceWidth ? Font::PlaceSmall : Font::Place;
        const bool placeUnknown = row.Unscheduled && row.Place == Lang::T(L"UNSCHEDULED", L"NON PRÉVU");
        Core::Text(placeFont, row.Place, columns.Place, line1, Core::Color(placeUnknown ? S.TextSoft : S.Text, alpha), Align::Left, columns.PlaceWidth, 1.f);

        if (state.Progress >= 0)
        {
            const D2D1_COLOR_F color = row.StatusTone == Tone::Info ? Style::ToneColor(Tone::Info) : state.EstColor;
            Progress(columns.Place, columns.Place + columns.PlaceWidth - 28, line2 - 5, state.Progress, color, alpha);
        }
        else
            Core::Text(Font::Placesub, row.PlaceSub, columns.Place, line2, Style::ToneColor(row.PlaceSubTone, alpha), Align::Left, columns.PlaceWidth);

        // scheduled, estimated (cross-fading when it changes) and the delay line typing out under it
        Core::Text(RowFont, row.Sched, columns.Sched, line1, Core::Color(S.TextSoft, alpha));
        if (state.EstMix < 1.f && !state.PreviousEst.empty())
            Core::Text(RowFont, state.PreviousEst, columns.Est, line1, Core::Fade(state.EstColor, std::min(motion.OldTextMaxAlpha, 1.f - state.EstMix) * alpha));
        Core::Text(RowFont, row.Est, columns.Est, line1, Core::Fade(state.EstColor, state.EstMix * alpha));
        Core::Text(Font::Delta, state.Delta.Visible(), columns.Est, line2, Style::ToneColor(row.DeltaTone, alpha), Align::Left, columns.Right - columns.Est, 0.8f);

        const float pulse = row.Pulse ? PillPulse(state.Phase) : 0.f;
        // On the top line, so the delay line can run under it; the row is tall enough that it
        // stays well clear of the highlight's top edge.
        Pill({columns.Status, line1 - PillAboveBaseline, columns.Right, line1 - PillAboveBaseline + PillHeight}, row.Status, state.PreviousStatus, state.StatusMix, state.StatusColor, pulse, alpha);
    }

    void DrawFlightRows(float top)
    {
        for (const auto& [key, state] : s_Rows)
            DrawRow(state, top);
    }

    void ResetFlightRows()
    {
        s_Rows.clear();
    }
}
