#include "Common.hpp"
#include "Initialization.h"

#include "UI/Core/Status.h"
#include "UI/Core/Strokes.h"
#include "UI/FontManager/FontManager.h"

#include "UI/Map/MapStyle.h"
#include "UI/Map/Projection.h"

#include "UI/Widgets/Animation/AnimationStyle.h"
#include "UI/Widgets/Badge/BadgeStyle.h"
#include "UI/Widgets/Break/BreakStyle.h"
#include "UI/Widgets/Card/CardStyle.h"
#include "UI/Widgets/FlightRow/FlightRowStyle.h"
#include "UI/Widgets/Highlight/HighlightStyle.h"
#include "UI/Widgets/Icon/Icon.h"
#include "UI/Widgets/Pill/PillStyle.h"
#include "UI/Widgets/Plane/Plane.h"
#include "UI/Widgets/Progress/ProgressStyle.h"

#include "UI/Panels/Background/Background.h"
#include "UI/Panels/Background/BackgroundStyle.h"
#include "UI/Panels/Header/Header.h"
#include "UI/Panels/Header/HeaderStyle.h"
#include "UI/Panels/Notification/Notification.h"
#include "UI/Panels/Notification/NotificationStyle.h"
#include "UI/Panels/Ticker/Ticker.h"
#include "UI/Panels/Ticker/TickerStyle.h"

namespace UI::Initialization
{
    bool Initialize()
    {
        Core::InitializeStatus();
        Core::InitializeStrokes();

        if (!FontManager::InitializeFonts())
            return false;

        Widgets::InitializeIcons();
        if (!Widgets::InitializePlane())
            return false;

        Map::InitializeProjection();

        Panels::InitializeBackground();
        Panels::InitializeHeader();
        Panels::InitializeTicker();
        Panels::InitializeNotifications();
        return true;
    }

    void InitializeStyles()
    {
        Animation::InitializeAnimationStyle();

        Widgets::InitializeBadgeStyle();
        Widgets::InitializeBreakStyle();
        Widgets::InitializeCardStyle();
        Widgets::InitializeFlightRowStyle();
        Widgets::InitializeHighlightStyle();
        Widgets::InitializePillStyle();
        Widgets::InitializeProgressStyle();

        Panels::InitializeBackgroundStyle();
        Panels::InitializeHeaderStyle();
        Panels::InitializeNotificationStyle();
        Panels::InitializeTickerStyle();

        Map::InitializeMapStyle();
    }
}
