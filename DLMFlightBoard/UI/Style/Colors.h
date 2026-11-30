#pragma once

// The palette (0xRRGGBB). Nothing draws with these directly: Style, MapStyle and the widget
// styles give them a job, and Config\style.json can override any of those.
namespace UI::Style::Colors
{
    inline constexpr uint32_t Black = 0x000000;
    inline constexpr uint32_t Ink = 0x070E19;
    inline constexpr uint32_t Midnight = 0x09111D;
    inline constexpr uint32_t Navy = 0x0B1524;
    inline constexpr uint32_t NavyLight = 0x0E1A2C;
    inline constexpr uint32_t Steel = 0x1B2A3F;

    inline constexpr uint32_t White = 0xEAF0F7;
    inline constexpr uint32_t Mist = 0x97A8C0;
    inline constexpr uint32_t Slate = 0x5E7190;

    inline constexpr uint32_t Gold = 0xF2B84B;
    inline constexpr uint32_t Green = 0x34D399;
    inline constexpr uint32_t Amber = 0xFBBF24;
    inline constexpr uint32_t Orange = 0xFB923C;
    inline constexpr uint32_t Red = 0xF87171;
    inline constexpr uint32_t Sky = 0x38BDF8;
    inline constexpr uint32_t Periwinkle = 0x8FB3E8;
    inline constexpr uint32_t Teal = 0x5EEAD4;

    // the map
    inline constexpr uint32_t Water = 0x08111C;
    inline constexpr uint32_t Land = 0x152438;
    inline constexpr uint32_t LandEdge = 0x284261;
    inline constexpr uint32_t LakeEdge = 0x223A57;
    inline constexpr uint32_t River = 0x173150;
    inline constexpr uint32_t RoadMajor = 0x2A3B53;
    inline constexpr uint32_t RoadMinor = 0x1F2D42;
    inline constexpr uint32_t MapBorder = 0x3B5477;
    inline constexpr uint32_t PlaceDot = 0x6F84A3;
    inline constexpr uint32_t PlaceLabel = 0x8798B2;
    inline constexpr uint32_t WaterLabel = 0x3A5A82;
    inline constexpr uint32_t RegionLabel = 0x2E4566;
    inline constexpr uint32_t Ring = 0x26456A;
    inline constexpr uint32_t Route = 0x31598C;
    inline constexpr uint32_t Track = 0x86A6D6;
}
