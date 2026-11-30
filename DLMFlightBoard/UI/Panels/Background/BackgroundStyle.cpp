#include "Common.hpp"
#include "BackgroundStyle.h"

#include "UI/Style/Style.h"

namespace UI::Panels
{
    BackgroundStyle g_BackgroundStyle;

    void InitializeBackgroundStyle()
    {
        g_BackgroundStyle.Screen = Style::Style.Background;
        g_BackgroundStyle.Board = Style::Style.Panel;
        g_BackgroundStyle.Roads = Style::Style.Panel;
        g_BackgroundStyle.Night = Style::Style.Header;
        g_BackgroundStyle.Edge = Style::Style.Border;
        g_BackgroundStyle.Shadow = Style::Style.Shadow;

        g_BackgroundStyle.ShadowWidth = 26.f;
        g_BackgroundStyle.ShadowAlpha = 0.45f;
    }
}
