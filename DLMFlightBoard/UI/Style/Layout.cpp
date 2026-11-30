#include "Common.hpp"
#include "Layout.h"

#include "FileManager/Settings.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"

namespace UI::Style
{
    LayoutConfig Layout;

    static constexpr float HeaderHeight = 92.f;
    static constexpr float BoardShare = 0.455f; // of the screen's width
    static constexpr float BoardMinWidth = 760.f;
    static constexpr float BoardMaxWidth = 920.f;

    static float s_LaidOutWidth = 0.f;
    static float s_LaidOutHeight = 0.f;
    static float s_LaidOutDpi = 0.f;

    void InitializeLayout()
    {
        Layout.Padding = 24.f;
        Layout.Rounding = 8.f;

        Layout.RoadsHeight = 276.f;
        Layout.TickerHeight = 40.f;

        Layout.HeroHeight = 312.f;
        Layout.RowHeight = 76.f;
        Layout.ListRowHeight = 46.f;
        Layout.SideInset = 30.f;

        Layout.NightDrift = 16.f;
        Layout.NightDriftPeriod = 900.f;

        RequestLayout();
    }

    void RequestLayout()
    {
        s_LaidOutWidth = 0.f;
    }

    bool UpdateLayout()
    {
        const float width = Core::g_Status.Width;
        const float height = Core::g_Status.Height;
        if (width == s_LaidOutWidth && height == s_LaidOutHeight && Core::g_Status.Dpi == s_LaidOutDpi)
            return false;

        s_LaidOutWidth = width;
        s_LaidOutHeight = height;
        s_LaidOutDpi = Core::g_Status.Dpi;

        Layout.Width = width;
        Layout.Height = height;
        Layout.HeaderHeight = Core::Snap(HeaderHeight);

        const float boardWidth = Core::Snap(std::clamp(width * BoardShare, BoardMinWidth, BoardMaxWidth));
        const bool roads = Features::Roads::Conditions::Enabled() && Layout.RoadsHeight > 0;
        const float roadsHeight = roads ? Core::Snap(Layout.RoadsHeight) : 0.f;
        const float tickerHeight = Config::g_Settings.TickerEnabled ? Core::Snap(Layout.TickerHeight) : 0.f;
        const float bottom = height - tickerHeight;

        Layout.Map = {0, Layout.HeaderHeight, Core::Snap(width - boardWidth), bottom - roadsHeight};
        Layout.Board = {Layout.Map.right, Layout.HeaderHeight, width, bottom - roadsHeight};
        Layout.Roads = {0, bottom - roadsHeight, width, bottom};
        Layout.Ticker = {0, bottom, width, height};

        ++Layout.Revision;
        return true;
    }
}
