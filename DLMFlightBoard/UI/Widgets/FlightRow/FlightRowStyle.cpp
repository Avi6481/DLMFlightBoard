#include "Common.hpp"
#include "FlightRowStyle.h"

#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"

namespace UI::Widgets
{
    FlightRowStyle g_FlightRowStyle;

    void InitializeFlightRowStyle()
    {
        g_FlightRowStyle.Text = Style::Style.Text;
        g_FlightRowStyle.TextSoft = Style::Style.TextSoft;
        g_FlightRowStyle.Line = Style::Style.Border;
        g_FlightRowStyle.Live = Style::Style.Good;
        g_FlightRowStyle.Unscheduled = Style::Style.Info;

        g_FlightRowStyle.Height = Style::Layout.RowHeight;
        g_FlightRowStyle.LeftInset = Style::Layout.SideInset;
        g_FlightRowStyle.RightInset = 28.f;
        g_FlightRowStyle.LiveDotX = 9.f; // in the gap left of the highlight
    }
}
