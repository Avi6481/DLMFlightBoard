#pragma once

namespace Features
{
    // What a colour is saying. The UI turns it into a colour (UI/Style/Tones.h).
    enum class Tone
    {
        Neutral,
        Good,
        Early,
        Warn,
        Severe,
        Bad,
        Info,
        Muted,
        Accent
    };

    // Picks a notification's icon.
    enum class EventKind
    {
        Info,
        PickedUp,
        Departed,
        Approach,
        Landed,
        Cancelled,
        Delayed,
        OnTime,
        Weather
    };
}
