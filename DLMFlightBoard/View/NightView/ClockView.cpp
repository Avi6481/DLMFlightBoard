#include "Common.hpp"
#include "NightView.h"

#include "FileManager/Settings.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"

using namespace UI;

namespace View::Night
{
    //        DETOUR LAKE · CDT9
    //            22:30
    //      THURSDAY 12 NOVEMBER
    void ClockView(float centerX, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const Config::Settings& settings = Config::g_Settings;
        const float brightness = S.NightBrightness;
        const double now = Core::g_Status.Now;
        const float clockBaseline = top + 196;

        Core::Text(Font::HeroLabel, settings.Title + L"  ·  " + Widen(settings.HomeCode), centerX, top, Core::Color(S.Accent, 0.8f * brightness), Align::Center, 0.f, 4.f);
        Core::Text(Font::NightClock, FormatHHMM(now), centerX, clockBaseline, Core::Color(S.Text, brightness), Align::Center, 0.f, 2.f);
        Core::Text(Font::NightDate, FormatDateLine(now), centerX, clockBaseline + 52, Core::Color(S.TextSoft, brightness), Align::Center, 0.f, 5.f);
    }
}
