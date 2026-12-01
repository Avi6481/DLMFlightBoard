#include "Common.hpp"
#include "MapView.h"

#include "Functions/FlightFeatures/Board/FeedStatus.h"
#include "Functions/Globals/Warnings.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Map
{
    //                              ⚠  schedule.json line 12: missing comma
    //                    ROADS ONTARIO 511 · ADS-B ADSB.LOL (ODBL) · FLIGHTAWARE
    void FeedStatusView(float legendRight)
    {
        const Style::StyleConfig& S = Style::Style;
        const D2D1_RECT_F& map = Style::Layout.Map;
        const float right = map.right - 24;
        const float room = right - legendRight - 30; // never run under the legend

        Core::Text(Font::Foot, FeedStatus::Attribution(), right, map.bottom - 16, Core::Color(S.TextDisabled), Align::Right, room, 1.f);

        // A problem with one of the files next to the exe is said on screen: nobody reads the log.
        const std::wstring& warning = Features::Warnings::Current();
        if (!warning.empty())
            Core::Text(Font::Legend, L"⚠  " + warning, right, map.bottom - 38, Core::Color(S.Bad), Align::Right, map.right - 60, 0.5f);
    }
}
