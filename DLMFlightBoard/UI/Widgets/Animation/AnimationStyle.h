#pragma once

namespace UI::Animation
{
    // Speeds are for value += (target - value) * (1 - exp(-speed * dt)); ~95% done after 3/speed s.
    struct AnimationStyle
    {
        float RowGlide;       // a row sliding to its new place (~0.21 s)
        float RowFade;        // a row fading in or out (~0.3 s)
        float EntranceRise;   // new rows rise this many px while fading in
        float HighlightGlide; // the "on camera" highlight following its card
        float Progress;       // progress-bar fill
        float ToneFade;       // status colour cross-fade (~0.5 s)
        float TextFade;       // old text dims out while new text fades in
        float LabelGlide;     // a map label moving to a new spot
        float PlaneFade;      // aircraft fading in or out on the map
        float ScreenFade;     // whole-screen cross-fade: language change, night mode (~0.5 s)
        float MapGlide;       // the map zooming out to make room for a flight, and back (~1.5 s)

        float OldTextMaxAlpha; // old text never shows brighter than this while fading out
        float TypeCharsPerSec; // typewriter for delay lines, notices and notifications
        float BreathePeriod;   // seconds per breath
        float PillPulseAlpha;  // how much an ARRIVING pill breathes
    };

    extern AnimationStyle g_AnimationStyle;

    void InitializeAnimationStyle();
}
