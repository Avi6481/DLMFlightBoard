#include "Common.hpp"
#include "CardStyle.h"

#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"

namespace UI::Widgets
{
    CardStyle g_CardStyle;

    void InitializeCardStyle()
    {
        g_CardStyle.Border = Style::Style.Border;
        g_CardStyle.Shadow = Style::Style.Shadow;

        g_CardStyle.Rounding = Style::Layout.Rounding;
        g_CardStyle.AccentBar = 3.f;
        g_CardStyle.AccentBorderAlpha = 0.45f;
        g_CardStyle.ShadowAlpha = 0.35f;
        g_CardStyle.ShadowOffset = 2.f;

        g_CardStyle.Accent = CardAccent::LeftBar;
    }
}
