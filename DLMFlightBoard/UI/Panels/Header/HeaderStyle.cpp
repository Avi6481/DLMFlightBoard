#include "Common.hpp"
#include "HeaderStyle.h"

#include "UI/Style/Style.h"

namespace UI::Panels
{
    HeaderStyle g_HeaderStyle;

    void InitializeHeaderStyle()
    {
        g_HeaderStyle.Background = Style::Style.Header;
        g_HeaderStyle.Text = Style::Style.Text;
        g_HeaderStyle.TextSoft = Style::Style.TextSoft;
        g_HeaderStyle.Accent = Style::Style.Accent;

        g_HeaderStyle.AccentLine = 2.f;
        g_HeaderStyle.PaddingX = 32.f;

        g_HeaderStyle.Emblem = {28.f, 18.f, 84.f, 74.f};
        g_HeaderStyle.EmblemRounding = 12.f;
        g_HeaderStyle.EmblemFillAlpha = 0.10f;
        g_HeaderStyle.EmblemBorderAlpha = 0.85f;
        g_HeaderStyle.EmblemBorderSize = 1.6f;
        g_HeaderStyle.EmblemPlaneScale = 1.05f;

        g_HeaderStyle.TitleX = 104.f;
        g_HeaderStyle.TitleBaseline = 48.f;
        g_HeaderStyle.SubtitleBaseline = 72.f;
        g_HeaderStyle.ClockBaseline = 66.f;
        g_HeaderStyle.DateGap = 22.f;
        g_HeaderStyle.DayBaseline = 43.f;
        g_HeaderStyle.DateBaseline = 64.f;

        g_HeaderStyle.Divider = Style::Style.Border;
        g_HeaderStyle.DividerAlpha = 0.8f;
        g_HeaderStyle.WeatherGap = 24.f;
    }
}
