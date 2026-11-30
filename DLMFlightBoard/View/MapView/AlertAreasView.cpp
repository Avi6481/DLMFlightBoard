#include "Common.hpp"
#include "MapView.h"

#include "Functions/WeatherFeatures/Alerts/Alerts.h"
#include "UI/Core/Draw.h"
#include "UI/Map/Projection.h"
#include "UI/Style/Tones.h"

using namespace UI;
using namespace Features::Weather;

namespace View::Map
{
    // An alert's outline, built once and kept for as long as the alert is active.
    static std::unordered_map<std::string, ComPtr<ID2D1PathGeometry>> s_Areas;

    void ResetAlertAreas()
    {
        s_Areas.clear();
    }

    static ComPtr<ID2D1PathGeometry> BuildArea(const WeatherAlert& alert)
    {
        ComPtr<ID2D1PathGeometry> area;
        if (FAILED(Core::Factory()->CreatePathGeometry(&area)))
            return nullptr;

        ComPtr<ID2D1GeometrySink> sink;
        area->Open(&sink);
        sink->SetFillMode(D2D1_FILL_MODE_WINDING);
        for (const auto& ring : alert.Rings)
        {
            if (ring.size() < 3)
                continue;

            sink->BeginFigure(UI::Map::Project(ring[0]), D2D1_FIGURE_BEGIN_FILLED);
            for (size_t i = 1; i < ring.size(); ++i)
                sink->AddLine(UI::Map::Project(ring[i]));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        }
        sink->Close();
        return area;
    }

    void AlertAreasView()
    {
        std::unordered_set<std::string> active;

        for (const WeatherAlert& alert : Alerts::Active)
        {
            active.insert(alert.Id);

            ComPtr<ID2D1PathGeometry>& area = s_Areas[alert.Id];
            if (!area)
                area = BuildArea(alert);
            if (!area)
                continue;

            const Features::Tone tone = Alerts::ToneOf(alert);
            Core::PathFilled(area.Get(), Style::ToneColor(tone, 0.10f));
            Core::Path(area.Get(), Style::ToneColor(tone, 0.45f), 1.2f, Core::g_Strokes.Dash.Get());
        }

        for (auto it = s_Areas.begin(); it != s_Areas.end();)
        {
            if (!active.count(it->first))
                it = s_Areas.erase(it);
            else
                ++it;
        }
    }
}
