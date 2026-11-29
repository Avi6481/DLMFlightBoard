#pragma once
// Every colour, timing and size the renderer uses lives here as a named value - never as a
// literal in drawing code. config\style.json overrides any of them and is reloaded live, so
// the look can be tuned by eye on the TV itself.
#include <cstdint>
#include <string>

namespace UI::Style
{

// Colour tokens (0xRRGGBB). Widgets only ever use these names.
struct Theme {
    // surfaces
    uint32_t background = 0x09111D;  // behind everything
    uint32_t header = 0x070E19;      // header bar, map label boxes, toasts
    uint32_t panel = 0x0B1524;       // flight board
    uint32_t panelLight = 0x0E1A2C;  // notice bar
    uint32_t border = 0x1B2A3F;      // dividers and outlines
    uint32_t shadow = 0x000000;
    // text: full, soft, disabled
    uint32_t text = 0xEAF0F7;
    uint32_t textSoft = 0x97A8C0;
    uint32_t textDisabled = 0x5E7190;
    // accent (used sparingly) + status
    uint32_t accent = 0xF2B84B;
    uint32_t good = 0x34D399;
    uint32_t warn = 0xFBBF24;
    uint32_t orange = 0xFB923C;      // orange-level weather alerts
    uint32_t bad = 0xF87171;
    uint32_t early = 0x38BDF8;
    uint32_t info = 0x8FB3E8;
    uint32_t lifr = 0xE879F9;
    // map
    uint32_t water = 0x08111C;
    uint32_t land = 0x152438;
    uint32_t landEdge = 0x284261;
    uint32_t lakeEdge = 0x223A57;
    uint32_t river = 0x173150;
    uint32_t roadMajor = 0x2A3B53;
    uint32_t roadMinor = 0x1F2D42;
    uint32_t mapBorder = 0x3B5477;
    uint32_t placeDot = 0x6F84A3;
    uint32_t placeLabel = 0x8798B2;
    uint32_t waterLabel = 0x3A5A82;
    uint32_t regionLabel = 0x2E4566;
    uint32_t ring = 0x26456A;
    uint32_t route = 0x31598C;
    uint32_t track = 0x86A6D6;       // today's flown paths
    uint32_t aurora = 0x5EEAD4;      // northern lights
};

// Speeds are for value += (target - value) * (1 - exp(-speed * dt)); ~95% done after 3/speed s.
struct MotionStyle {
    float rowGlide = 14;          // board row sliding to its new place (~0.21 s)
    float rowFade = 10;           // row fading in / out (~0.3 s)
    float entranceRise = 6;       // new rows rise this many px while fading in
    float highlightGlide = 18;    // "next flight" highlight following its row
    float progress = 14;          // progress-bar fill
    float toneFade = 6;           // status colour cross-fade (~0.5 s)
    float textFade = 8;           // old text dims out while new text fades in
    float oldTextMaxAlpha = 0.35f;// old text never shows brighter than this while fading out
    float labelGlide = 12;        // map label moving to a new spot
    float planeFade = 8;          // aircraft fading in / out on the map
    float typeCharsPerSec = 40;   // typewriter for delay lines, notices and notifications
    float breatheAlpha = 0.04f;   // idle breathing (+0..10 / 255)
    float breathePeriod = 3.2f;   // seconds per breath
    float pillPulseAlpha = 0.18f; // how much an ARRIVING pill breathes
    float screenFade = 6;         // whole-screen cross-fade: language change, night mode (~0.5 s)
};

struct TickerStyle {
    float height = 40;            // bar along the bottom of the screen
    float speed = 80;             // px per second the text crawls
    float gap = 56;               // between items
};

struct MapStyle {
    float trackAlpha = 0.4f;     // today's flown paths, drawn as one faint layer (overlaps don't add up)
    float trackWidth = 1.5f;
    float trackGapShare = 0.7f;   // dotted stretch below radar coverage, relative to the solid part
};

// The quiet screen between the last departure and the next one.
struct NightStyle {
    float brightness = 0.6f;      // text and accents are scaled down by this
    float drift = 16;             // px the content wanders, so a static clock never burns in
    float driftPeriod = 900;      // seconds for one slow loop
};

struct BoardStyle {
    float heroHeight = 312;               // the NEXT DEPARTURE card
    float overheadRow = 46;
    float rowHeight = 76;
    float sectionHeight = 52;
    float columnHeight = 28;
    float sideInset = 30;
    float highlightFill = 22.f / 255.f;   // faint white fill
    float highlightBorder = 38.f / 255.f; // faint 1 px white border
    float accentBar = 3;                  // accent bar on the highlight's left edge
    float corner = 8;                     // EasyTrainer Layout.Rounding
    // How cards show their colour: 0 = left bar (EasyTrainer LeftAccent), 1 = tinted border,
    // 2 = line along the top edge, 3 = none (plain border).
    int cardAccent = 0;
    float accentBorderAlpha = 0.45f;      // for the tinted-border style
    float roadsPanel = 276;               // Ontario 511 panel under the map (0 = none)
};

struct ToastStyle {
    float width = 600;
    float gap = 6;        // between stacked notifications
    float edge = 12;      // from the map edge
    float holdSec = 9;    // reading time, counted after the text has finished typing
    int maxVisible = 4;
};

struct Style {
    Theme theme;
    MotionStyle motion;
    BoardStyle board;
    ToastStyle toast;
    MapStyle map;
    TickerStyle ticker;
    NightStyle night;
};

// Applies overrides from a style.json file on top of `s`. Unknown keys are ignored.
bool LoadStyle(const std::wstring& path, Style& s, std::wstring& err);
}
