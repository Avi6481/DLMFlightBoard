#include "Common.hpp"
#include "Break.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"

namespace UI::Widgets
{
    void Break(const std::wstring& label, float x, float right, float baseline, const std::wstring& rightText, float alpha)
    {
        const BreakStyle& S = g_BreakStyle;
        const D2D1_COLOR_F text = Core::Color(S.Text, alpha);

        const float labelWidth = Core::Text(Font::HeroLabel, label, x, baseline, text, Align::Left, 0.f, S.LabelSpacing).width;
        const float rightWidth = rightText.empty() ? 0.f : Core::Text(Font::Colhead, rightText, right, baseline, text, Align::Right, 0.f, S.RightSpacing).width;

        const float lineY = baseline - 4.5f; // the middle of the capitals
        const float lineX0 = x + labelWidth + S.TextGap;
        const float lineX1 = right - (rightWidth > 0 ? rightWidth + S.TextGap : 0.f);
        if (lineX1 > lineX0 + 4)
            Core::HLine(lineX0, lineX1, lineY, Core::Color(S.Line, S.LineAlpha * alpha));
    }

    WidgetData Break(const std::wstring& label, const std::wstring& rightText)
    {
        const BreakStyle& S = g_BreakStyle;

        SetCursor(Core::Snap(Cursor()));
        const WidgetData data = Begin(S.Height);

        Break(label, data.X + S.Inset, data.Right() - S.Inset, data.Y + S.Baseline, rightText);
        return data;
    }
}
