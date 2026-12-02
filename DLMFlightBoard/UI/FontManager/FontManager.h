#pragma once

namespace UI
{
    // Every text size on the screen has a name. Sizes are in DIPs on the 1080-high canvas.
    enum class Font
    {
        Title,
        Subtitle,
        Clock,
        Date,
        Colhead,
        Flight,
        Sub,
        Place,
        Placesub,
        Time,
        Delta,
        Pill,
        MapPlace,
        MapWater,
        MapRegion,
        Airport,
        AirportHome,
        AirportCode,
        Plane,
        PlaneSmall,
        Legend,
        Foot,
        Notice,
        Toast,
        Badge,
        PlaceSmall,
        HeroLabel,
        HeroDest,
        HeroDestSmall,
        HeroTime,
        HeroText,
        HeroCount,
        OverTitle,
        OverText,
        AlertTitle,
        NightClock,
        NightDate,
        QuietTemp,
        Count
    };
}

namespace UI::FontManager
{
    bool InitializeFonts();
    IDWriteTextFormat* Format(Font font);
    IDWriteInlineObject* Ellipsis(Font font);
}
