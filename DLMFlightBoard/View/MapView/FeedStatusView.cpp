#include "Common.hpp"
#include "MapView.h"

#include "Functions/FlightFeatures/Board/FeedStatus.h"
#include "Functions/Globals/Warnings.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Map
{
    //                              ⚠  schedule.json line 12: missing comma
    //                                              ● LIVE · 3 S AGO
    //                  MAP NATURAL EARTH · ADS-B ADSB.LOL (ODBL) · ROADS ONTARIO 511
    void FeedStatusView(float legendRight)
    {
        const Style::StyleConfig& S = Style::Style;
        const D2D1_RECT_F& map = Style::Layout.Map;
        const float right = map.right - 24;
        const float room = right - legendRight - 30; // never run under the legend

        const FeedStatus::Line status = FeedStatus::Current(Core::g_Status.Now);
        const float statusWidth = Core::Text(Font::Legend, status.Text, right, map.bottom - 36, Core::Color(S.TextSoft), Align::Right, room - 20, 1.f).width;
        const float dotAlpha = status.Pulse ? 0.7f + 0.3f * Animation::Wave() : 1.f;
        Core::CircleFilled({right - statusWidth - 12, map.bottom - 40.5f}, 4.5f, Style::ToneColor(status.Tone, dotAlpha));

        Core::Text(Font::Foot, FeedStatus::Attribution(), right, map.bottom - 16, Core::Color(S.TextDisabled), Align::Right, room, 1.f);

        // A problem with one of the files next to the exe is said on screen: nobody reads the log.
        const std::wstring& warning = Features::Warnings::Current();
        if (!warning.empty())
            Core::Text(Font::Legend, L"⚠  " + warning, right, map.bottom - 60, Core::Color(S.Bad), Align::Right, map.right - 60, 0.5f);
    }
}
