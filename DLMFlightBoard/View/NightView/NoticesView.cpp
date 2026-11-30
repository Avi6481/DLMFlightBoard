#include "Common.hpp"
#include "NightView.h"

#include "Functions/WeatherFeatures/Alerts/Alerts.h"
#include "Functions/WeatherFeatures/Aurora/Aurora.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Weather;

namespace View::Night
{
    static constexpr int MaxAlerts = 2;

    // [aurora] NORTHERN LIGHTS · Good chance tonight · Kp 4 · best around 22:00
    static bool DrawAurora(float centerX, float baseline)
    {
        const Style::StyleConfig& S = Style::Style;
        const float brightness = S.NightBrightness;

        const AuroraOutlook outlook = Aurora::Current(Core::g_Status.Now);
        if (outlook.Level <= 0)
            return false;

        const std::wstring title = Lang::T(L"NORTHERN LIGHTS", L"AURORES BORÉALES");
        const std::wstring detail = L"  ·  " + Aurora::Text(outlook);
        const float titleWidth = Core::TextWidth(Font::OverTitle, title, 2.f);
        const float detailWidth = Core::TextWidth(Font::OverText, detail);
        const float left = centerX - (titleWidth + detailWidth + 34) / 2;

        Widgets::Icon(Icons::Icon::Aurora, {left + 12, baseline - 7}, 24, Core::Color(S.Aurora, brightness));
        Core::Text(Font::OverTitle, title, left + 34, baseline, Core::Color(S.Aurora, brightness), Align::Left, 0.f, 2.f);
        Core::Text(Font::OverText, detail, left + 34 + titleWidth, baseline, Core::Color(S.TextSoft, brightness));
        return true;
    }

    // ⚠ FREEZING RAIN WARNING · Timmins - Cochrane
    static void DrawAlert(const WeatherAlert& alert, float centerX, float baseline)
    {
        const Style::StyleConfig& S = Style::Style;
        const float brightness = S.NightBrightness;
        const D2D1_COLOR_F color = Style::ToneColor(Alerts::ToneOf(alert), brightness);

        const std::wstring name = Lang::Upper(Alerts::NameOf(alert));
        const std::wstring area = L"  ·  " + Alerts::AreaOf(alert);
        const float nameWidth = Core::TextWidth(Font::OverTitle, name, 2.f);
        const float areaWidth = Core::TextWidth(Font::OverText, area);
        const float left = centerX - (nameWidth + areaWidth) / 2;

        Widgets::Icon(Icons::Icon::Warning, {left - 18, baseline - 7}, 22, color);
        Core::Text(Font::OverTitle, name, left, baseline, color, Align::Left, 0.f, 2.f);
        Core::Text(Font::OverText, area, left + nameWidth, baseline, Core::Color(S.TextSoft, brightness), Align::Left, Style::Layout.Width - 80 - (left + nameWidth));
    }

    void NoticesView(float centerX, float baseline)
    {
        if (DrawAurora(centerX, baseline))
            baseline += 40;

        // Weather warnings touching the mine or a destination (real data only).
        int shown = 0;
        for (const WeatherAlert& alert : Alerts::Active)
        {
            if (alert.Airports.empty() || shown >= MaxAlerts)
                continue;

            DrawAlert(alert, centerX, baseline);
            baseline += 30;
            ++shown;
        }
    }
}
