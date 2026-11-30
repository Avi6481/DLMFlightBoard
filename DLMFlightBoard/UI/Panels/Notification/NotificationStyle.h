#pragma once

namespace UI::Panels
{
    struct NotificationStyle
    {
        uint32_t Background;
        uint32_t Text;

        float BackgroundAlpha;
        float Width; // at most; a short message gets a narrower card
        float MinWidth;
        float Height;
        float GapFromEdge; // from the map's top-left corner
        float GapBetween;

        float HoldSeconds; // reading time, counted after the text has finished typing
        int MaxVisible;
        int MaxQueued;

        float IconSize;
        float ProgressBarHeight;
    };

    extern NotificationStyle g_NotificationStyle;

    void InitializeNotificationStyle();
}
