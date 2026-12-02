#include "Common.hpp"
#include "Header.h"
#include "HeaderStyle.h"

#include "FileManager/Settings.h"
#include "Functions/WeatherFeatures/Mine/MineWeather.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Widgets/Plane/Plane.h"

namespace UI::Panels
{
    static constexpr float Bleed = 4.f;

    void InitializeHeader()
    {
    }

    static void DrawEmblem()
    {
        const HeaderStyle& S = g_HeaderStyle;
        const D2D1_POINT_2F center{(S.Emblem.left + S.Emblem.right) / 2, (S.Emblem.top + S.Emblem.bottom) / 2};

        Core::RectFilled(S.Emblem, Core::Color(S.Accent, S.EmblemFillAlpha), S.EmblemRounding);
        Core::Rect(Core::Deflate(S.Emblem, S.EmblemBorderSize * 0.5f), Core::Color(S.Accent, S.EmblemBorderAlpha), S.EmblemRounding - 0.5f, S.EmblemBorderSize);
        Widgets::Plane(center, Widgets::PlaneHeading::Climbing, S.EmblemPlaneScale, Core::Color(S.Accent));
    }

    static void DrawTitle()
    {
        const HeaderStyle& S = g_HeaderStyle;
        const Config::Settings& settings = Config::g_Settings;

        Core::Text(Font::Title, settings.Title, S.TitleX, S.TitleBaseline, Core::Color(S.Text), Align::Left, 0.f, 2.5f);
        Core::Text(Font::Subtitle, Lang::Fr() ? settings.SubtitleFr : settings.Subtitle, S.TitleX + 1, S.SubtitleBaseline, Core::Color(S.Accent), Align::Left, 0.f, 3.f);
    }

    //   −5°  ·  FEELS −12   │
    //   AT THE MINE  ·  NW 15 KM/H
    static void DrawMineWeather(float right)
    {
        namespace Mine = Features::Weather::Mine;
        const HeaderStyle& S = g_HeaderStyle;
        if (!Mine::HasNow(Core::g_Status.Now))
            return;

        const Mine::Observation& obs = Mine::Now;
        const int temp = static_cast<int>(std::lround(obs.TempC));
        const int feels = static_cast<int>(std::lround(Mine::FeelsLike(obs)));
        std::wstring top = Mine::Degrees(obs.TempC);
        if (feels < temp)
            top += Lang::T(L"  ·  FEELS ", L"  ·  RESSENTI ") + Mine::Degrees(feels);
        std::wstring bottom = Lang::T(L"AT THE MINE", L"À LA MINE");
        const std::wstring wind = Mine::Wind(obs);
        if (!wind.empty())
            bottom += L"  ·  " + Lang::Upper(wind);

        Core::VLine(right, S.DayBaseline - 18, S.DateBaseline + 4, Core::Color(S.Divider, S.DividerAlpha));
        const float x = right - S.WeatherGap;
        Core::Text(Font::Date, top, x, S.DayBaseline, Core::Color(S.Text), Align::Right, 0.f, 2.f);
        Core::Text(Font::Date, bottom, x, S.DateBaseline, Core::Color(S.TextSoft), Align::Right, 0.f, 2.f);
    }

    static void DrawClock(bool showMineWeather)
    {
        const HeaderStyle& S = g_HeaderStyle;
        const float right = Style::Layout.Width - S.PaddingX;

        const float clockWidth = Core::Text(Font::Clock, FormatHHMM(Core::g_Status.Now), right, S.ClockBaseline, Core::Color(S.Text), Align::Right, 0.f, 1.f).width;

        // "THURSDAY 12 NOVEMBER": the day on one line, the date under it.
        const std::wstring date = FormatDateLine(Core::g_Status.Now);
        const size_t space = date.find(L' ');
        const float dateRight = right - clockWidth - S.DateGap;
        Core::Text(Font::Date, date.substr(0, space), dateRight, S.DayBaseline, Core::Color(S.Text), Align::Right, 0.f, 2.f);
        Core::Text(Font::Date, space == std::wstring::npos ? L"" : date.substr(space + 1), dateRight, S.DateBaseline, Core::Color(S.TextSoft), Align::Right, 0.f, 2.f);
        if (!showMineWeather)
            return;

        const float dateWidth = std::max(Core::TextWidth(Font::Date, date.substr(0, space), 2.f),
                                         Core::TextWidth(Font::Date, space == std::wstring::npos ? L"" : date.substr(space + 1), 2.f));
        DrawMineWeather(dateRight - dateWidth - S.WeatherGap);
    }

    void DrawHeader(bool showMineWeather)
    {
        const HeaderStyle& S = g_HeaderStyle;
        const float width = Style::Layout.Width;
        const float height = Style::Layout.HeaderHeight;

        Core::RectFilled({-Bleed, -Bleed, width + Bleed, height}, Core::Color(S.Background));

        const float line = std::max(1.f, std::round(S.AccentLine * Core::g_Status.Dpi / 96.f)) * Core::Pixel();
        Core::RectFilled({-Bleed, height - line, width + Bleed, height}, Core::Color(S.Accent));

        DrawEmblem();
        DrawTitle();
        DrawClock(showMineWeather);
    }
}
