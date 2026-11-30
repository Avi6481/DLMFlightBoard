#include "Common.hpp"
#include "Basemap.h"
#include "MapPaths.h"
#include "MapStyle.h"
#include "Projection.h"

#include "FileManager/Settings.h"
#include "Functions/MapFeatures/Region/MapData.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Panels/Notification/NotificationStyle.h"
#include "UI/Style/Layout.h"

namespace UI::Map
{
    using Features::Map::MapFeature;
    using Features::Map::MapLayer;
    using Features::Map::MapLayerId;

    static constexpr int MaxPlaceLabels = 30;
    static constexpr double AirportClearNm = 14; // towns this close to an airport aren't named: the airport is

    static ComPtr<ID2D1Bitmap1> s_Basemap;
    static std::vector<D2D1_RECT_F> s_AirportLabelRects;
    static std::vector<D2D1_RECT_F> s_PlaceLabelRects;
    static D2D1_RECT_F s_LegendRect{};

    const std::vector<D2D1_RECT_F>& AirportLabelRects()
    {
        return s_AirportLabelRects;
    }

    const std::vector<D2D1_RECT_F>& PlaceLabelRects()
    {
        return s_PlaceLabelRects;
    }

    D2D1_RECT_F LegendRect()
    {
        return s_LegendRect;
    }

    void ReleaseBasemap()
    {
        s_Basemap.Reset();
    }

    void LayoutMap()
    {
        const D2D1_RECT_F& map = Style::Layout.Map;
        const Config::Settings& settings = Config::g_Settings;

        UpdateProjection();
        ReleaseBasemap();

        s_LegendRect = {map.left + 20, map.bottom - 16 - 36, map.left + 20 + 700, map.bottom - 16};

        s_AirportLabelRects.clear();
        const Config::Airport* home = settings.Home();
        for (const auto& airport : settings.Airports)
        {
            if (!airport.ShowOnMap)
                continue;

            const D2D1_POINT_2F p = Project(airport.Ll());
            const bool isHome = home && airport.Code == home->Code;
            const float labelWidth = std::max(Core::TextWidth(isHome ? Font::AirportHome : Font::Airport, airport.City, 1.5f),
                                              Core::TextWidth(Font::AirportCode, Widen(airport.Code), 1.2f));
            const float labelX = p.x + (isHome ? 24.f : 16.f);
            s_AirportLabelRects.push_back({p.x - (isHome ? 20.f : 16.f), p.y - 20, labelX + labelWidth + 4, p.y + 24});
        }
    }

    static bool Free(const D2D1_RECT_F& rect, const std::vector<D2D1_RECT_F>& taken, float pad)
    {
        for (const auto& other : taken)
            if (Core::Overlaps(rect, other, pad))
                return false;

        return true;
    }

    // Region and water names sit at fixed spots, when there is room.
    static void DrawFixedLabels(const D2D1_RECT_F& area, std::vector<D2D1_RECT_F>& taken)
    {
        const MapStyle& S = g_MapStyle;

        struct FixedLabel
        {
            const wchar_t* Text;
            double Lat, Lon;
            Font Face;
            float Spacing;
            uint32_t Color;
        };
        const FixedLabel labels[] = {
            {L"O N T A R I O", 47.75, -83.25, Font::MapRegion, 2.f, S.RegionLabel},
            {L"Q U É B E C", 48.55, -77.25, Font::MapRegion, 2.f, S.RegionLabel},

            {L"James Bay", 51.75, -80.55, Font::MapWater, 1.f, S.WaterLabel},
            {L"Lake Huron", 44.85, -82.25, Font::MapWater, 1.f, S.WaterLabel},
            {L"Georgian Bay", 45.3, -80.95, Font::MapWater, 1.f, S.WaterLabel},
            {L"Lake Ontario", 43.62, -77.7, Font::MapWater, 1.f, S.WaterLabel},
            {L"Lake Abitibi", 48.62, -79.9, Font::MapWater, 0.5f, S.WaterLabel},
            {L"Lake Nipissing", 46.2, -79.85, Font::MapWater, 0.5f, S.WaterLabel},
            {L"Lake Simcoe", 44.38, -79.35, Font::MapWater, 0.5f, S.WaterLabel},
            {L"Lake Timiskaming", 47.35, -79.4, Font::MapWater, 0.5f, S.WaterLabel},
        };

        for (const auto& label : labels)
        {
            const D2D1_POINT_2F p = Project(label.Lat, label.Lon);
            const float width = Core::TextWidth(label.Face, label.Text, label.Spacing);
            const D2D1_RECT_F rect{p.x - width / 2, p.y - 13, p.x + width / 2, p.y + 5};
            if (!Core::Inside(area, rect) || !Free(rect, taken, 4))
                continue;

            Core::Text(label.Face, label.Text, p.x, p.y, Core::Color(label.Color), Align::Center, 0.f, label.Spacing);
            taken.push_back(rect);
        }
    }

    // Towns from settings.json "map" -> "places": a dot and a name on whichever side is free.
    static void DrawPlaceLabels(const D2D1_RECT_F& area, std::vector<D2D1_RECT_F>& taken)
    {
        const MapStyle& S = g_MapStyle;
        const Config::Settings& settings = Config::g_Settings;

        const MapLayer* places = Features::Map::g_Region.Layer(MapLayerId::Places);
        if (!places)
            return;

        std::vector<const MapFeature*> wanted;
        for (const auto& feature : places->Features)
        {
            if (feature.Klass > 9 || feature.Parts.empty() || feature.Parts[0].empty())
                continue;

            bool listed = settings.MapPlaces.empty();
            for (const auto& name : settings.MapPlaces)
                if (_wcsicmp(name.c_str(), feature.Name.c_str()) == 0)
                    listed = true;
            if (listed)
                wanted.push_back(&feature);
        }
        std::sort(wanted.begin(), wanted.end(), [](const MapFeature* a, const MapFeature* b)
                  { return a->Klass != b->Klass ? a->Klass < b->Klass : a->Value > b->Value; });

        int placed = 0;
        for (const MapFeature* feature : wanted)
        {
            if (placed >= MaxPlaceLabels)
                break;

            const Geo::LL at{feature->Parts[0][0].Lat, feature->Parts[0][0].Lon};
            bool nearAirport = false;
            for (const auto& airport : settings.Airports)
                if (airport.ShowOnMap && Geo::DistNm(at, airport.Ll()) < AirportClearNm)
                    nearAirport = true;
            if (nearAirport)
                continue;

            const D2D1_POINT_2F p = Project(at);
            const float width = Core::TextWidth(Font::MapPlace, feature->Name);
            const D2D1_RECT_F dot{p.x - 4, p.y - 4, p.x + 4, p.y + 4};
            const D2D1_RECT_F right{p.x + 6, p.y - 9, p.x + 8 + width, p.y + 7};
            const D2D1_RECT_F left{p.x - 8 - width, p.y - 9, p.x - 6, p.y + 7};

            const D2D1_RECT_F* choice = nullptr;
            for (const D2D1_RECT_F* side : {&right, &left})
            {
                if (!Core::Inside(area, *side) || !Free(*side, taken, 3) || !Free(dot, taken, 1))
                    continue;

                choice = side;
                break;
            }
            if (!choice)
                continue;

            Core::CircleFilled(p, 2.4f, Core::Color(S.PlaceDot));
            Core::Text(Font::MapPlace, feature->Name, choice == &right ? p.x + 7 : p.x - 7, p.y + 4.5f, Core::Color(S.PlaceLabel),
                       choice == &right ? Align::Left : Align::Right);
            taken.push_back(*choice);
            taken.push_back(dot);
            ++placed;
        }
    }

    static void DrawLabels()
    {
        const D2D1_RECT_F& map = Style::Layout.Map;

        // Kept clear: the airports' own names, the legend, the status lines and the notification corner.
        std::vector<D2D1_RECT_F> taken = s_AirportLabelRects;
        taken.push_back(s_LegendRect);
        taken.push_back({map.right - 460, map.bottom - 64, map.right, map.bottom});
        taken.push_back({map.left, map.top, map.left + Panels::g_NotificationStyle.Width + 30, map.top + 80});
        const size_t first = taken.size();

        const D2D1_RECT_F area = Core::Deflate(map, 14);
        DrawFixedLabels(area, taken);
        DrawPlaceLabels(area, taken);

        s_PlaceLabelRects.assign(taken.begin() + static_cast<std::ptrdiff_t>(first), taken.end());
    }

    static void DrawLand()
    {
        const MapStyle& S = g_MapStyle;
        const Features::Map::MapData& region = Features::Map::g_Region;
        ID2D1StrokeStyle* round = Core::g_Strokes.Round.Get();

        if (region.Empty())
            return;

        // Polygons are filled one feature at a time: the two lake sources overlap, and a
        // combined even-odd fill would cancel the duplicates out.
        auto fillEach = [&](const MapLayer* layer, uint32_t fill, uint32_t edge, float edgeWidth)
        {
            if (!layer)
                return;

            for (const auto& feature : layer->Features)
            {
                MapLayer one;
                one.Features.push_back(feature);
                if (auto path = LayerPath(&one, true, 0, 255))
                {
                    Core::PathFilled(path.Get(), Core::Color(fill));
                    Core::Path(path.Get(), Core::Color(edge), edgeWidth, round);
                }
            }
        };

        fillEach(region.Layer(MapLayerId::Land), S.Land, S.LandEdge, 1.0f);
        Core::Path(LayerPath(region.Layer(MapLayerId::Rivers), false, 0, 7).Get(), Core::Color(S.River), 1.1f, round);
        Core::Path(LayerPath(region.Layer(MapLayerId::Rivers), false, 8, 9).Get(), Core::Color(S.River, 0.8f), 0.7f, round);
        fillEach(region.Layer(MapLayerId::Lakes), S.Water, S.LakeEdge, 0.9f);
        Core::Path(LayerPath(region.Layer(MapLayerId::Roads), false, 2, 2).Get(), Core::Color(S.RoadMinor), 0.9f, round);
        Core::Path(LayerPath(region.Layer(MapLayerId::Roads), false, 1, 1).Get(), Core::Color(S.RoadMajor), 1.4f, round);
        Core::Path(LayerPath(region.Layer(MapLayerId::Borders), false, 0, 1).Get(), Core::Color(S.Border), 1.2f, Core::g_Strokes.Dash.Get());
    }

    // Dashed lines to the airports flights really go to, and dotted range rings around the mine.
    static void DrawRoutesAndRings()
    {
        const MapStyle& S = g_MapStyle;
        const Config::Settings& settings = Config::g_Settings;

        const Config::Airport* home = settings.Home();
        if (!home)
            return;

        for (const auto& airport : settings.Airports)
        {
            if (!airport.ShowOnMap || !airport.Route || airport.Code == home->Code)
                continue;

            Core::Path(GreatCirclePath(airport.Ll(), home->Ll(), 64).Get(), Core::Color(S.Route, 0.9f), 1.6f, Core::g_Strokes.Dash.Get());
        }

        for (double nm : settings.MapRangeRingsNm)
        {
            if (nm > 0)
                Core::Path(CirclePath(home->Ll(), nm).Get(), Core::Color(S.Ring), 1.0f, Core::g_Strokes.Dot.Get());
        }
    }

    void UpdateBasemap()
    {
        if (s_Basemap)
            return;

        const D2D1_RECT_F& map = Style::Layout.Map;
        const float dpi = Core::g_Status.Dpi;
        const float scale = dpi / 96.f;
        const UINT pixelWidth = static_cast<UINT>(std::lround((map.right - map.left) * scale));
        const UINT pixelHeight = static_cast<UINT>(std::lround((map.bottom - map.top) * scale));
        if (pixelWidth == 0 || pixelHeight == 0)
            return;

        ID2D1DeviceContext* context = Core::Context();
        const D2D1_BITMAP_PROPERTIES1 properties =
            D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi, dpi);
        if (FAILED(context->CreateBitmap(D2D1::SizeU(pixelWidth, pixelHeight), nullptr, 0, &properties, &s_Basemap)))
        {
            s_Basemap.Reset();
            return;
        }

        context->SetTarget(s_Basemap.Get());
        context->SetDpi(dpi, dpi);
        context->BeginDraw();
        context->SetTransform(D2D1::Matrix3x2F::Translation(-map.left, -map.top));
        context->Clear(Core::Color(g_MapStyle.Water));

        DrawLand();
        DrawRoutesAndRings();
        DrawLabels();

        context->EndDraw();
        context->SetTarget(nullptr);
    }

    void DrawBasemap()
    {
        const D2D1_RECT_F& map = Style::Layout.Map;

        if (s_Basemap)
            Core::Context()->DrawBitmap(s_Basemap.Get(), map, 1.f, D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        else
            Core::RectFilled(map, Core::Color(g_MapStyle.Water));
    }
}
