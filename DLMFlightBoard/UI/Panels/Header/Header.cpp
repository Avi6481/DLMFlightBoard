#include "Common.hpp"
#include "Header.h"
#include "HeaderStyle.h"

#include "FileManager/Settings.h"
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

    static void DrawClock()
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
    }

    void DrawHeader()
    {
        const HeaderStyle& S = g_HeaderStyle;
        const float width = Style::Layout.Width;
        const float height = Style::Layout.HeaderHeight;

        Core::RectFilled({-Bleed, -Bleed, width + Bleed, height}, Core::Color(S.Background));

        const float line = std::max(1.f, std::round(S.AccentLine * Core::g_Status.Dpi / 96.f)) * Core::Pixel();
        Core::RectFilled({-Bleed, height - line, width + Bleed, height}, Core::Color(S.Accent));

        DrawEmblem();
        DrawTitle();
        DrawClock();
    }
}
