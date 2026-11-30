#pragma once
#include "Functions/MapFeatures/Region/MapData.h"

// Shapes on the map, already projected to the screen.
namespace UI::Map
{
    ComPtr<ID2D1PathGeometry> Polyline(const std::vector<D2D1_POINT_2F>& points);
    ComPtr<ID2D1PathGeometry> GreatCirclePath(Geo::LL from, Geo::LL to, int segments);
    ComPtr<ID2D1PathGeometry> CirclePath(Geo::LL center, double radiusNm);

    // One geometry for a basemap layer's features of class `minClass`..`maxClass`.
    ComPtr<ID2D1PathGeometry> LayerPath(const Features::Map::MapLayer* layer, bool closed, int minClass, int maxClass);
}
