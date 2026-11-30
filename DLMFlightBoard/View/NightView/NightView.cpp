#include "Common.hpp"
#include "NightView.h"

#include "UI/Core/Status.h"
#include "UI/Panels/Background/Background.h"
#include "UI/Style/Layout.h"

using namespace UI;

namespace View::Night
{
    static constexpr float TwoPi = 6.2831853f;
    static constexpr float ClockBaseline = 196.f; // under the top of the picture
    static constexpr float CardTop = ClockBaseline + 100.f;
    static constexpr float NoticesGap = 46.f;

    void View()
    {
        const Style::LayoutConfig& layout = Style::Layout;

        Panels::DrawNightBackground();

        // One slow loop every NightDriftPeriod seconds.
        const float phase = static_cast<float>(std::fmod(Core::g_Status.Now, static_cast<double>(layout.NightDriftPeriod)) / layout.NightDriftPeriod) * TwoPi;
        const float centerX = layout.Width / 2 + layout.NightDrift * std::sin(phase);
        const float top = layout.Height * 0.26f + layout.NightDrift * 0.6f * std::sin(phase * 2.f + 1.f);

        ClockView(centerX, top);
        const float cardBottom = DepartureView(centerX, top + CardTop);
        NoticesView(centerX, cardBottom + NoticesGap);
    }
}
