#pragma once

namespace UI::Core
{
    // This frame, for everything that draws.
    struct Status
    {
        double Now;      // the board's clock, UTC epoch seconds
        float DeltaTime; // seconds since the last frame (capped)
        uint64_t Frame;

        float Width; // canvas in DIPs; the height is always 1080, whatever the TV's resolution
        float Height;
        float Dpi;

        bool Night;            // the night screen is up instead of the board
        bool Quiet;            // the daytime quiet screen is up instead of the board
        bool Primed;           // false on the first frame after start-up or waking: things appear in place
        bool LanguageSwitched; // first frame in a new language: nothing retypes or cross-fades
    };

    extern Status g_Status;

    void InitializeStatus();
}
