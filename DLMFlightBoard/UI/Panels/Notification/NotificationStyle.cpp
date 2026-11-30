#include "Common.hpp"
#include "NotificationStyle.h"

#include "UI/Style/Style.h"

namespace UI::Panels
{
    NotificationStyle g_NotificationStyle;

    void InitializeNotificationStyle()
    {
        g_NotificationStyle.Background = Style::Style.Header;
        g_NotificationStyle.Text = Style::Style.Text;

        g_NotificationStyle.BackgroundAlpha = 0.95f;
        g_NotificationStyle.Width = 600.f;
        g_NotificationStyle.MinWidth = 260.f;
        g_NotificationStyle.Height = 48.f;
        g_NotificationStyle.GapFromEdge = 12.f;
        g_NotificationStyle.GapBetween = 6.f;

        g_NotificationStyle.HoldSeconds = 9.f;
        g_NotificationStyle.MaxVisible = 4;
        g_NotificationStyle.MaxQueued = 12;

        g_NotificationStyle.IconSize = 20.f;
        g_NotificationStyle.ProgressBarHeight = 2.f;
    }
}
