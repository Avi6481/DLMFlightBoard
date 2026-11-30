#include "Common.hpp"
#include "MapStyle.h"

#include "UI/Style/Colors.h"

namespace UI::Map
{
    MapStyle g_MapStyle;

    void InitializeMapStyle()
    {
        g_MapStyle.Water = Style::Colors::Water;
        g_MapStyle.Land = Style::Colors::Land;
        g_MapStyle.LandEdge = Style::Colors::LandEdge;
        g_MapStyle.LakeEdge = Style::Colors::LakeEdge;
        g_MapStyle.River = Style::Colors::River;
        g_MapStyle.RoadMajor = Style::Colors::RoadMajor;
        g_MapStyle.RoadMinor = Style::Colors::RoadMinor;
        g_MapStyle.Border = Style::Colors::MapBorder;
        g_MapStyle.PlaceDot = Style::Colors::PlaceDot;
        g_MapStyle.PlaceLabel = Style::Colors::PlaceLabel;
        g_MapStyle.WaterLabel = Style::Colors::WaterLabel;
        g_MapStyle.RegionLabel = Style::Colors::RegionLabel;
        g_MapStyle.Ring = Style::Colors::Ring;
        g_MapStyle.Route = Style::Colors::Route;
        g_MapStyle.Track = Style::Colors::Track;

        g_MapStyle.TrackAlpha = 0.4f;
        g_MapStyle.TrackWidth = 1.5f;
        g_MapStyle.TrackGapShare = 0.7f;
    }
}
