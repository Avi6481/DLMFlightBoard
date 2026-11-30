#include "Common.hpp"
#include "MapView.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Map/Basemap.h"
#include "UI/Map/MapStyle.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Map
{
    using Features::Tone;

    struct LegendItem
    {
        bool Track; // a line for today's flown paths; otherwise an aircraft
        D2D1_COLOR_F Color;
        std::wstring Text;
    };

    // What the aircraft colours mean, plus today's lines (and grey traffic when it's switched on).
    static std::vector<LegendItem> Items()
    {
        std::vector<LegendItem> items;

        if (BoardData::Current().HasSchedule)
        {
            items.push_back({false, Style::ToneColor(Tone::Good), Lang::T(L"ON TIME", L"À L'HEURE")});
            items.push_back({false, Style::ToneColor(Tone::Warn), Lang::T(L"DELAYED", L"RETARDÉ")});
            items.push_back({false, Style::ToneColor(Tone::Early), Lang::T(L"EARLY", L"EN AVANCE")});
            items.push_back({false, Style::ToneColor(Tone::Info), Lang::T(L"UNSCHEDULED", L"NON PRÉVU")});
        }
        else
        {
            items.push_back({false, Style::ToneColor(Tone::Accent), Lang::T(L"COMING IN", L"EN ARRIVÉE")});
            items.push_back({false, Style::ToneColor(Tone::Info), Lang::T(L"LEAVING", L"EN DÉPART")});
        }

        if (Config::g_Settings.ShowOtherTraffic)
            items.push_back({false, Core::Color(Style::Style.TextDisabled, 0.9f), Lang::T(L"OTHER TRAFFIC", L"AUTRE TRAFIC")});

        items.push_back({true, Core::Color(UI::Map::g_MapStyle.Track), Lang::T(L"TODAY'S FLIGHTS", L"VOLS DU JOUR")});
        return items;
    }

    // [ ✈ COMING IN   ✈ LEAVING   ╱ TODAY'S FLIGHTS ]
    float LegendView()
    {
        const Style::StyleConfig& S = Style::Style;
        const UI::Map::MapStyle& map = UI::Map::g_MapStyle;
        const std::vector<LegendItem> items = Items();

        float width = 32;
        for (const LegendItem& item : items)
            width += 24 + Core::TextWidth(Font::Legend, item.Text, 1.f) + 22;
        width -= 22;

        const D2D1_RECT_F slot = UI::Map::LegendRect();
        const D2D1_RECT_F box{slot.left, slot.top, slot.left + width, slot.bottom};
        Core::RectFilled(box, Core::Color(S.Header, 0.82f), 8);
        Core::Rect(Core::Deflate(box, 0.5f), Core::Color(S.Border), 8, 1.f);

        float x = box.left + 16;
        const float middle = (box.top + box.bottom) / 2;
        for (const LegendItem& item : items)
        {
            if (item.Track)
                Core::Line({x - 1, middle + 3}, {x + 17, middle - 3}, Core::Fade(item.Color, std::min(1.f, map.TrackAlpha * 1.6f)), map.TrackWidth, Core::g_Strokes.Round.Get());
            else
                Widgets::Plane({x + 8, middle}, Widgets::PlaneHeading::Climbing, 0.52f, item.Color);

            x += 24;
            x += Core::Text(Font::Legend, item.Text, x, middle + 4.5f, Core::Color(S.TextSoft), Align::Left, 0.f, 1.f).width + 22;
        }

        return box.right;
    }
}
