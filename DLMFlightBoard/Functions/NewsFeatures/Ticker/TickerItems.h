#pragma once
#include "Functions/Globals/Tone.h"

// What the ticker along the bottom says: closures and incidents on the roads home, weather
// warnings, then Canada headlines, each with a coloured tag.
namespace Features::News::Ticker
{
    struct Item
    {
        std::wstring Tag; // "ROADS", "WEATHER", "CBC NEWS"
        std::wstring Text;
        Tone Tone = Tone::Accent;
    };

    std::vector<Item> Items(); // in the board's language, in the order they crawl by
}
