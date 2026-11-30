#include "Common.hpp"
#include "PillStyle.h"

namespace UI::Widgets
{
    PillStyle g_PillStyle;

    void InitializePillStyle()
    {
        g_PillStyle.Rounding = 6.f;
        g_PillStyle.FillAlpha = 0.12f;
        g_PillStyle.BorderAlpha = 0.55f;
        g_PillStyle.LetterSpacing = 1.2f;

        g_PillStyle.LargeRounding = 7.f;
        g_PillStyle.LargeFillAlpha = 0.14f;
        g_PillStyle.LargeBorderAlpha = 0.6f;
        g_PillStyle.LargeLetterSpacing = 1.5f;

        g_PillStyle.BorderSize = 1.2f;
        g_PillStyle.TextOffset = 5.f;
    }
}
