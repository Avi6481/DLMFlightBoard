#include "Common.hpp"
#include "TickerStyle.h"

#include "UI/Style/Style.h"

namespace UI::Panels
{
    TickerStyle g_TickerStyle;

    void InitializeTickerStyle()
    {
        g_TickerStyle.Background = Style::Style.Header;
        g_TickerStyle.Border = Style::Style.Border;
        g_TickerStyle.Text = Style::Style.Text;
        g_TickerStyle.Separator = Style::Style.TextDisabled;

        g_TickerStyle.Speed = 80.f;
        g_TickerStyle.Gap = 56.f;
        g_TickerStyle.FadeWidth = 40.f;

        g_TickerStyle.TagHeight = 22.f;
        g_TickerStyle.TagPaddingX = 8.f;
        g_TickerStyle.TagGap = 12.f;
    }
}
