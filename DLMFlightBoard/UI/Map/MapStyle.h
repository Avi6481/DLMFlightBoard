#pragma once

namespace UI::Map
{
    struct MapStyle
    {
        uint32_t Water;
        uint32_t Land;
        uint32_t LandEdge;
        uint32_t LakeEdge;
        uint32_t River;
        uint32_t RoadMajor;
        uint32_t RoadMinor;
        uint32_t Border; // provincial border
        uint32_t PlaceDot;
        uint32_t PlaceLabel;
        uint32_t WaterLabel;
        uint32_t RegionLabel;
        uint32_t Ring;  // range rings around the mine
        uint32_t Route; // dashed lines to the airports flights really go to
        uint32_t Track; // today's flown paths

        float TrackAlpha; // drawn as one faint layer, so overlaps don't add up
        float TrackWidth;
        float TrackGapShare; // the dotted stretch below radar coverage, relative to the solid part
    };

    extern MapStyle g_MapStyle;

    void InitializeMapStyle();
}
