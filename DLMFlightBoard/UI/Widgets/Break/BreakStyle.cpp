#include "Common.hpp"
#include "BreakStyle.h"

#include "UI/Style/Style.h"

namespace UI::Widgets
{
    BreakStyle g_BreakStyle;

    void InitializeBreakStyle()
    {
        g_BreakStyle.Text = Style::Style.TextDisabled;
        g_BreakStyle.Line = Style::Style.Border;

        g_BreakStyle.LineAlpha = 0.5f;
        g_BreakStyle.TextGap = 8.f;
        g_BreakStyle.LabelSpacing = 3.f;
        g_BreakStyle.RightSpacing = 2.f;

        g_BreakStyle.Height = 36.f;
        g_BreakStyle.Baseline = 20.f;
        g_BreakStyle.Inset = 4.f;
    }
}
