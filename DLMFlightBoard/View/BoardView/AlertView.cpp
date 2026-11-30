#include "Common.hpp"
#include "BoardView.h"

#include "Functions/WeatherFeatures/Alerts/Alerts.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Core/Widget.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Weather;

namespace View::Board
{
    static constexpr float StripHeight = 60.f;
    static constexpr float StripGap = 16.f;
    static constexpr double SecondsPerAlert = 8.0; // several alerts take turns, cross-fading

    static std::vector<WeatherAlert> s_Shown; // kept while the strip fades out
    static float s_Height = 0.f;
    static float s_Alpha = 0.f;

    // "Timmins - Cochrane  ·  until 18:00" (with the day when it runs past tomorrow)
    static std::wstring AreaAndEnd(const WeatherAlert& alert)
    {
        std::wstring text = Alerts::AreaOf(alert);
        if (alert.Ends <= 0)
            return text;

        const double hours = (alert.Ends - Core::g_Status.Now) / 3600.0;
        text += Lang::T(L"  ·  until ", L"  ·  jusqu'à ");
        if (hours >= 20)
            text += std::wstring(Lang::DayShort(LocalDateOf(alert.Ends).Wday)) + L" ";
        return text + FormatHHMM(alert.Ends);
    }

    // ┃ ⚠  FREEZING RAIN WARNING                                1 OF 2
    // ┃    Timmins - Cochrane · until 18:00
    static void DrawStrip(D2D1_RECT_F card, float alpha)
    {
        if (s_Shown.empty())
            return;

        const size_t count = s_Shown.size();
        const double cycle = Core::g_Status.Now / SecondsPerAlert;
        const size_t index = count > 1 ? static_cast<size_t>(std::fmod(std::floor(cycle), static_cast<double>(count))) : 0;
        const float turn = static_cast<float>(cycle - std::floor(cycle));
        const float textAlpha = count > 1 ? std::min(1.f, turn * 6.f) * std::min(1.f, (1.f - turn) * 6.f) : 1.f;

        const WeatherAlert& alert = s_Shown[index];
        const Features::Tone tone = Alerts::ToneOf(alert);
        const float textWidth = card.right - card.left - 160;

        Widgets::Card(card, Core::Color(Style::Style.PanelLight), Style::ToneColor(tone), alpha);
        Widgets::Icon(Icons::Icon::Warning, {card.left + 32, (card.top + card.bottom) / 2}, 28, Style::ToneColor(tone, alpha));
        Core::Text(Font::AlertTitle, Lang::Upper(Alerts::NameOf(alert)), card.left + 58, card.top + 27, Style::ToneColor(tone, alpha * textAlpha), Align::Left, textWidth, 1.5f);
        Core::Text(Font::OverText, AreaAndEnd(alert), card.left + 58, card.top + 48, Core::Color(Style::Style.TextSoft, alpha * textAlpha), Align::Left, textWidth);

        if (count > 1)
            Core::Text(Font::Colhead, std::to_wstring(index + 1) + Lang::T(L" OF ", L" DE ") + std::to_wstring(count), card.right - 18, card.top + 36,
                       Core::Color(Style::Style.TextDisabled, alpha), Align::Right, 0.f, 2.f);
    }

    void AlertView()
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const bool primed = Core::g_Status.Primed;

        const std::vector<WeatherAlert> relevant = Alerts::Relevant();
        if (!relevant.empty())
            s_Shown = relevant;

        // The strip opens and closes by gliding; the sections under it move with it.
        const float targetHeight = relevant.empty() ? 0.f : StripHeight + StripGap;
        const float targetAlpha = relevant.empty() ? 0.f : 1.f;
        s_Height = primed ? Animation::Ease(s_Height, targetHeight, motion.RowGlide) : targetHeight;
        s_Alpha = primed ? Animation::Ease(s_Alpha, targetAlpha, motion.RowFade) : targetAlpha;

        const Widgets::WidgetData row = Widgets::Begin(s_Height);
        if (s_Alpha > 0.01f)
            DrawStrip({row.X, row.Y, row.Right(), row.Y + StripHeight}, s_Alpha);
    }
}
