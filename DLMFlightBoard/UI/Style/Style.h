#pragma once
// Every colour, timing and size the renderer uses lives here as a named value - never as a
// literal in drawing code. config\style.json overrides any of them and is reloaded live, so
// the look can be tuned by eye on the TV itself.
#include <cstdint>
#include <string>

namespace UI::Style
{
    // Colour tokens (0xRRGGBB). Widgets only ever use these names.
    struct Theme
    {
        // surfaces
        uint32_t Background = 0x09111D; // behind everything
        uint32_t Header = 0x070E19;     // header bar, map label boxes, toasts
        uint32_t Panel = 0x0B1524;      // flight board
        uint32_t PanelLight = 0x0E1A2C; // notice bar
        uint32_t Border = 0x1B2A3F;     // dividers and outlines
        uint32_t Shadow = 0x000000;
        // text: full, soft, disabled
        uint32_t Text = 0xEAF0F7;
        uint32_t TextSoft = 0x97A8C0;
        uint32_t TextDisabled = 0x5E7190;
        // accent (used sparingly) + status
        uint32_t Accent = 0xF2B84B;
        uint32_t Good = 0x34D399;
        uint32_t Warn = 0xFBBF24;
        uint32_t Orange = 0xFB923C; // orange-level weather alerts
        uint32_t Bad = 0xF87171;
        uint32_t Early = 0x38BDF8;
        uint32_t Info = 0x8FB3E8;
        uint32_t Lifr = 0xE879F9;
        // map
        uint32_t Water = 0x08111C;
        uint32_t Land = 0x152438;
        uint32_t LandEdge = 0x284261;
        uint32_t LakeEdge = 0x223A57;
        uint32_t River = 0x173150;
        uint32_t RoadMajor = 0x2A3B53;
        uint32_t RoadMinor = 0x1F2D42;
        uint32_t MapBorder = 0x3B5477;
        uint32_t PlaceDot = 0x6F84A3;
        uint32_t PlaceLabel = 0x8798B2;
        uint32_t WaterLabel = 0x3A5A82;
        uint32_t RegionLabel = 0x2E4566;
        uint32_t Ring = 0x26456A;
        uint32_t Route = 0x31598C;
        uint32_t Track = 0x86A6D6;  // today's flown paths
        uint32_t Aurora = 0x5EEAD4; // northern lights
    };

    // Speeds are for value += (target - value) * (1 - exp(-speed * dt)); ~95% done after 3/speed s.
    struct MotionStyle
    {
        float RowGlide = 14;           // board row sliding to its new place (~0.21 s)
        float RowFade = 10;            // row fading in / out (~0.3 s)
        float EntranceRise = 6;        // new rows rise this many px while fading in
        float HighlightGlide = 18;     // "next flight" highlight following its row
        float Progress = 14;           // progress-bar fill
        float ToneFade = 6;            // status colour cross-fade (~0.5 s)
        float TextFade = 8;            // old text dims out while new text fades in
        float OldTextMaxAlpha = 0.35f; // old text never shows brighter than this while fading out
        float LabelGlide = 12;         // map label moving to a new spot
        float PlaneFade = 8;           // aircraft fading in / out on the map
        float TypeCharsPerSec = 40;    // typewriter for delay lines, notices and notifications
        float BreatheAlpha = 0.04f;    // idle breathing (+0..10 / 255)
        float BreathePeriod = 3.2f;    // seconds per breath
        float PillPulseAlpha = 0.18f;  // how much an ARRIVING pill breathes
        float ScreenFade = 6;          // whole-screen cross-fade: language change, night mode (~0.5 s)
    };

    struct TickerStyle
    {
        float Height = 40; // bar along the bottom of the screen
        float Speed = 80;  // px per second the text crawls
        float Gap = 56;    // between items
    };

    struct MapStyle
    {
        float TrackAlpha = 0.4f; // today's flown paths, drawn as one faint layer (overlaps don't add up)
        float TrackWidth = 1.5f;
        float TrackGapShare = 0.7f; // dotted stretch below radar coverage, relative to the solid part
    };

    // The quiet screen between the last departure and the next one.
    struct NightStyle
    {
        float Brightness = 0.6f; // text and accents are scaled down by this
        float Drift = 16;        // px the content wanders, so a static clock never burns in
        float DriftPeriod = 900; // seconds for one slow loop
    };

    struct BoardStyle
    {
        float HeroHeight = 312; // the NEXT DEPARTURE card
        float OverheadRow = 46;
        float RowHeight = 76;
        float SectionHeight = 52;
        float ColumnHeight = 28;
        float SideInset = 30;
        float HighlightFill = 22.f / 255.f;   // faint white fill
        float HighlightBorder = 38.f / 255.f; // faint 1 px white border
        float AccentBar = 3;                  // accent bar on the highlight's left edge
        float Corner = 8;                     // EasyTrainer Layout.Rounding
        // How cards show their colour: 0 = left bar (EasyTrainer LeftAccent), 1 = tinted border,
        // 2 = line along the top edge, 3 = none (plain border).
        int CardAccent = 0;
        float AccentBorderAlpha = 0.45f; // for the tinted-border style
        float RoadsPanel = 276;          // Ontario 511 panel under the map (0 = none)
    };

    struct ToastStyle
    {
        float Width = 600;
        float Gap = 6;     // between stacked notifications
        float Edge = 12;   // from the map edge
        float HoldSec = 9; // reading time, counted after the text has finished typing
        int MaxVisible = 4;
    };

    struct Style
    {
        Theme Theme;
        MotionStyle Motion;
        BoardStyle Board;
        ToastStyle Toast;
        MapStyle Map;
        TickerStyle Ticker;
        NightStyle Night;
    };

    // Applies overrides from a style.json file on top of `s`. Unknown keys are ignored.
    bool LoadStyle(const std::wstring& path, Style& s, std::wstring& err);
}
