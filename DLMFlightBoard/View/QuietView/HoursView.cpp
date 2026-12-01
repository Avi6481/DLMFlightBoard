#include "Common.hpp"
#include "QuietView.h"

#include "Functions/WeatherFeatures/Mine/MineWeather.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Break/Break.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
namespace Mine = Features::Weather::Mine;

namespace View::Quiet
{
    static constexpr size_t Columns = 8;
    static constexpr double StepSec = 2 * 3600; // every other hour: the next 16 hours
    static constexpr float BreakBaseline = 14.f;
    static constexpr float TimeBaseline = 54.f;
    static constexpr float IconCenter = 84.f;
    static constexpr float IconSize = 32.f;
    static constexpr float TempBaseline = 134.f;
    static constexpr float PopBaseline = 160.f;
    static constexpr float Height = 168.f;

    // NEXT HOURS ──────────────────────────────────────────
    //  14:00   16:00   18:00   20:00 ...
    //   ☁       ❄       ❄       ☾
    //  −4°     −5°     −7°     −9°
    //          40 %    40 %
    float HoursView(float left, float right, float top)
    {
        const Style::StyleConfig& S = Style::Style;
        const double now = Core::g_Status.Now;

        std::vector<const Mine::Hour*> hours;
        double next = 0;
        for (const Mine::Hour& hour : Mine::Outlook.Hours)
        {
            if (hour.Time + 1800 < now || hour.Time < next)
                continue;
            hours.push_back(&hour);
            next = hour.Time + StepSec;
            if (hours.size() == Columns)
                break;
        }
        if (hours.empty())
            return top;

        Widgets::Break(Lang::T(L"NEXT HOURS", L"PROCHAINES HEURES"), left, right, top + BreakBaseline, Lang::T(L"CHANCE OF PRECIPITATION", L"RISQUE DE PRÉCIPITATIONS"));

        const float cell = (right - left) / Columns;
        for (size_t i = 0; i < hours.size(); ++i)
        {
            const Mine::Hour& hour = *hours[i];
            const float center = left + cell * (i + 0.5f);
            Core::Text(Font::HeroLabel, FormatHHMM(hour.Time), center, top + TimeBaseline, Core::Color(S.TextSoft), Align::Center, 0.f, 2.f);
            Widgets::Icon(Icons::CanadaIcon(hour.Icon), {center, top + IconCenter}, IconSize, Core::Color(S.Text));
            Core::Text(Font::HeroDestSmall, Mine::Degrees(hour.TempC), center, top + TempBaseline, Core::Color(S.Text), Align::Center);
            if (hour.Pop >= 20)
                Core::Text(Font::OverText, std::to_wstring(hour.Pop) + L" %", center, top + PopBaseline, Core::Color(S.Info), Align::Center);
        }
        return top + Height;
    }
}
