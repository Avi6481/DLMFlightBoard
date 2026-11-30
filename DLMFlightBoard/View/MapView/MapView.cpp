#include "Common.hpp"
#include "MapView.h"

#include "UI/Core/Draw.h"
#include "UI/Map/Basemap.h"
#include "UI/Style/Layout.h"

using namespace UI;

namespace View::Map
{
    static bool s_Primed = false;

    bool Primed()
    {
        return s_Primed;
    }

    void View()
    {
        Core::PushClip(Style::Layout.Map);
        UI::Map::DrawBasemap();
        AlertAreasView();
        DayTracksView();
        AirportsView();
        PlanesView();
        AuroraView();
        Core::PopClip();

        const float legendRight = LegendView();
        FeedStatusView(legendRight);

        s_Primed = true;
    }

    void Reset()
    {
        ResetAlertAreas();
        ResetDayTracks();
        ResetPlanes();
        s_Primed = false;
    }
}
