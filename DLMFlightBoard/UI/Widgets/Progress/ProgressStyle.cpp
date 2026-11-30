#include "Common.hpp"
#include "ProgressStyle.h"

#include "UI/Style/Style.h"

namespace UI::Widgets
{
    ProgressStyle g_ProgressStyle;

    void InitializeProgressStyle()
    {
        g_ProgressStyle.Track = Style::Style.Border;
        g_ProgressStyle.End = Style::Style.TextDisabled;

        g_ProgressStyle.Thickness = 3.f;
        g_ProgressStyle.FillAlpha = 0.85f;
        g_ProgressStyle.EndRadius = 3.f;
        g_ProgressStyle.PlaneScale = 0.46f;

        g_ProgressStyle.LargeThickness = 4.f;
        g_ProgressStyle.LargeFillAlpha = 0.9f;
        g_ProgressStyle.LargeEndRadius = 4.f;
        g_ProgressStyle.LargePlaneScale = 0.55f;
    }
}
