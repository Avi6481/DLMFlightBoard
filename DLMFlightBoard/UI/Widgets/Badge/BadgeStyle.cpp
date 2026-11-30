#include "Common.hpp"
#include "BadgeStyle.h"

namespace UI::Widgets
{
    BadgeStyle g_BadgeStyle;

    void InitializeBadgeStyle()
    {
        g_BadgeStyle.Rounding = 4.f;
        g_BadgeStyle.PaddingX = 8.f;
        g_BadgeStyle.TintAlpha = 0.18f;
    }
}
