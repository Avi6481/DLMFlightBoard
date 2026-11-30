#include "Common.hpp"
#include "Tones.h"
#include "Style.h"

#include "UI/Core/Draw.h"

namespace UI::Style
{
    D2D1_COLOR_F ToneColor(Features::Tone tone, float alpha)
    {
        switch (tone)
        {
            case Features::Tone::Good:
                return Core::Color(Style.Good, alpha);
            case Features::Tone::Early:
                return Core::Color(Style.Early, alpha);
            case Features::Tone::Warn:
                return Core::Color(Style.Warn, alpha);
            case Features::Tone::Severe:
                return Core::Color(Style.Orange, alpha);
            case Features::Tone::Bad:
                return Core::Color(Style.Bad, alpha);
            case Features::Tone::Info:
                return Core::Color(Style.Info, alpha);
            case Features::Tone::Muted:
                return Core::Color(Style.TextDisabled, alpha);
            case Features::Tone::Accent:
                return Core::Color(Style.Accent, alpha);
            default:
                return Core::Color(Style.TextSoft, alpha);
        }
    }

    D2D1_COLOR_F RoadColor(int level, float alpha)
    {
        switch (level)
        {
            case 0:
            case 1:
                return Core::Color(Style.Good, alpha);
            case 2:
                return Core::Color(Style.Warn, alpha);
            case 3:
            case 4:
                return Core::Color(Style.Bad, alpha);
            default:
                return Core::Color(Style.TextDisabled, alpha);
        }
    }
}
