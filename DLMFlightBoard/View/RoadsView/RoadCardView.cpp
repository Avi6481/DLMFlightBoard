#include "Common.hpp"
#include "RoadsView.h"

#include "Functions/RoadFeatures/Daylight/Daylight.h"
#include "Functions/RoadFeatures/Summary/RoadSummary.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Badge/Badge.h"
#include "UI/Widgets/Icon/Icon.h"

using namespace UI;
using namespace Features::Roads;

namespace View::Roads
{
    static constexpr float StripHeight = 6.f;
    static constexpr float SectionGap = 2.f;

    // [11] [655]                                   ▣ ON CAMERA
    static void DrawShields(const RoadStatus& road, float left, float right, float top, float onCamera)
    {
        const Style::StyleConfig& S = Style::Style;

        // "11 · 655": one small white shield per highway number.
        float x = left;
        size_t position = 0;
        while (position <= road.Highways.size())
        {
            const size_t separator = road.Highways.find(L" · ", position);
            const std::wstring number = road.Highways.substr(position, separator == std::wstring::npos ? std::wstring::npos : separator - position);
            const float width = Core::TextWidth(Font::Badge, number, 0.5f) + 12;
            const D2D1_RECT_F shield{Core::Snap(x), top + 13, Core::Snap(x + width), top + 32};

            Widgets::Badge(shield, number, Core::Color(S.Text, 0.92f), Core::Color(S.Header), shield.bottom - 5);
            x += width + 6;
            if (separator == std::wstring::npos)
                break;
            position = separator + 3;
        }

        if (onCamera > 0.f)
        {
            const D2D1_COLOR_F accent = Core::Color(S.Accent, onCamera);
            const float textWidth = Core::Text(Font::Badge, Lang::T(L"ON CAMERA", L"EN IMAGES"), right, top + 27, accent, Align::Right, 0.f, 1.5f).width;
            Widgets::Icon(Icons::Icon::Camera, {right - textWidth - 13, top + 22}, 15, accent);
        }
    }

    // The drive from the north town (left) to the south town (right), in 511's own sections.
    // All bare: one quiet line. Otherwise the sections in colour, with the worst stretch pointed
    // at and named underneath. Returns the space the name took (empty when nothing was named).
    static D2D1_RECT_F DrawConditionStrip(const RoadStatus& road, float left, float right, float y)
    {
        const Style::StyleConfig& S = Style::Style;
        const float width = right - left;

        double totalKm = 0;
        int worst = -1;
        for (const RoadStatus::Section& section : road.Sections)
        {
            totalKm += section.Km;
            worst = std::max(worst, section.Level);
        }

        if (totalKm <= 0 || worst <= 1)
        {
            const float pixel = Core::Pixel();
            const float lineY = Core::Snap(y + StripHeight / 2);
            Core::RectFilled({left, lineY - pixel, right, lineY + pixel}, worst >= 0 ? Core::Color(S.Good, 0.5f) : Core::Color(S.Border));
            return {};
        }

        // The longest section in the first run of worst sections is the one that gets named.
        const RoadStatus::Section* named = nullptr;
        float runLeft = 0.f, runRight = 0.f, longest = -1.f;
        bool inRun = false, runDone = false;

        float x = left;
        const float available = width - SectionGap * static_cast<float>(road.Sections.size() - 1);
        for (const RoadStatus::Section& section : road.Sections)
        {
            const float sectionWidth = std::max(2.f, available * static_cast<float>(section.Km / totalKm));
            const bool bad = section.Level == worst;

            // The problem stands out, the rest steps back.
            D2D1_COLOR_F color = section.Level < 0 ? Core::Color(S.TextDisabled, 0.35f) : Style::RoadColor(section.Level);
            if (!bad)
                color = Core::Fade(color, 0.55f);
            Core::RectFilled({x, bad ? y - 1 : y, x + sectionWidth, bad ? y + StripHeight + 1 : y + StripHeight}, color, 3);

            if (bad && !runDone)
            {
                if (!inRun)
                    runLeft = x;
                inRun = true;
                runRight = x + sectionWidth;
                if (static_cast<float>(section.Km) > longest)
                {
                    longest = static_cast<float>(section.Km);
                    named = &section;
                }
            }
            else if (inRun)
                runDone = true;

            x += sectionWidth + SectionGap;
        }

        if (!named)
            return {};

        const float middle = (runLeft + runRight) / 2;
        const D2D1_COLOR_F color = Style::RoadColor(worst);

        // a pointer under the stretch
        ComPtr<ID2D1PathGeometry> pointer;
        if (SUCCEEDED(Core::Factory()->CreatePathGeometry(&pointer)))
        {
            ComPtr<ID2D1GeometrySink> sink;
            pointer->Open(&sink);
            sink->BeginFigure({middle, y + StripHeight + 3}, D2D1_FIGURE_BEGIN_FILLED);
            const D2D1_POINT_2F base[] = {{middle + 4.5f, y + StripHeight + 8}, {middle - 4.5f, y + StripHeight + 8}};
            sink->AddLines(base, 2);
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            Core::PathFilled(pointer.Get(), color);
        }

        const std::wstring place = Summary::Place(named->Where[Lang::Fr() ? 1 : 0]);
        const float placeWidth = std::min(Core::TextWidth(Font::Foot, place, 0.5f), width);
        const float placeX = std::clamp(middle - placeWidth / 2, left, right - placeWidth);
        Core::Text(Font::Foot, place, placeX, y + 29, color, Align::Left, width, 0.5f);
        return {placeX - 6, y + 14, placeX + placeWidth + 6, y + 32};
    }

    // COCHRANE                                         TIMMINS
    // The two towns at the ends of the strip, unless the problem's name needs the room.
    static void DrawTowns(const RoadStatus& road, float left, float right, float y, const D2D1_RECT_F& named)
    {
        const size_t dash = road.Name.find(L" – ");
        if (dash == std::wstring::npos)
            return;

        const D2D1_COLOR_F color = Core::Color(Style::Style.TextDisabled);
        const std::wstring north = Lang::Upper(road.Name.substr(0, dash));
        const std::wstring south = Lang::Upper(road.Name.substr(dash + 3));
        const float northWidth = Core::TextWidth(Font::Colhead, north, 1.f);
        const float southWidth = Core::TextWidth(Font::Colhead, south, 1.f);
        const bool somethingNamed = named.right > named.left;

        if (!somethingNamed || !Core::Overlaps({left, y + 14, left + northWidth, y + 32}, named))
            Core::Text(Font::Colhead, north, left, y + 27, color, Align::Left, (right - left) / 2, 1.f);
        if (!somethingNamed || !Core::Overlaps({right - southWidth, y + 14, right, y + 32}, named))
            Core::Text(Font::Colhead, south, right, y + 27, color, Align::Right, 0.f, 1.f);
    }

    static Icons::Icon ConditionIcon(const RoadStatus& road)
    {
        if (road.Level == 4)
            return Icons::Icon::Cross;
        if (Summary::HasIncident(road))
            return Icons::Icon::Warning;
        if (road.Level < 0)
            return Icons::Icon::Clock;

        const std::wstring condition = Lang::Lower(road.Cond[0]);
        if (condition.find(L"ice") != std::wstring::npos)
            return Icons::Icon::Ice;
        if (condition.find(L"snow") != std::wstring::npos)
            return Icons::Icon::Snow;

        return road.Level == 1 ? Icons::Icon::Drizzle : Icons::Icon::Check;
    }

    // Breaks a line at the last space that still fits; the rest goes on a second line.
    static void SplitInTwo(std::wstring& first, std::wstring& second, float width)
    {
        if (Core::TextWidth(Font::Foot, first, 0.5f) <= width)
            return;

        for (size_t i = first.size(); i-- > 1;)
        {
            if (first[i] != L' ' || Core::TextWidth(Font::Foot, first.substr(0, i), 0.5f) > width)
                continue;

            second = first.substr(i + 1);
            first = first.substr(0, i);
            return;
        }
    }

    // ⚠ Collision                     (a collision first, otherwise the worst surface report)
    // Highway 11 at Driftwood
    // Road: partly snow covered
    static void DrawHeadline(const RoadStatus& road, float left, float width, float baseline, bool worstSectionNamed)
    {
        const Style::StyleConfig& S = Style::Style;
        const bool incident = Summary::HasIncident(road);
        const D2D1_COLOR_F accent = RoadAccent(road);
        Summary::Headline headline = Summary::HeadlineOf(road, worstSectionNamed);

        Widgets::Icon(ConditionIcon(road), {left + 10, baseline - 7}, 20, accent);

        const Font font = Core::TextWidth(Font::HeroText, headline.Head) <= width - 28 ? Font::HeroText : Font::OverText;
        Core::Text(font, headline.Head, left + 28, baseline, road.Level >= 2 || incident ? accent : Core::Color(S.Text), Align::Left, width - 28);

        if (headline.Note2.empty())
            SplitInTwo(headline.Note1, headline.Note2, width);

        const D2D1_COLOR_F noteColor = incident ? Core::Color(S.Warn) : Core::Color(S.TextSoft);
        Core::Text(Font::Foot, headline.Note1, left, baseline + 23, noteColor, Align::Left, width, 0.5f);
        Core::Text(Font::Foot, headline.Note2, left, baseline + 41, incident ? Core::Color(S.TextSoft) : noteColor, Align::Left, width, 0.5f);
    }

    // ≈ 270 km                                      ☾ Dark at 17:27
    static void DrawFooter(const RoadStatus& road, size_t index, float left, float right, float baseline)
    {
        const D2D1_COLOR_F color = Core::Color(Style::Style.TextDisabled);

        Core::Text(Font::Foot, Summary::Length(road), left, baseline, color, Align::Left, 0.f, 0.5f);

        const std::wstring dark = Daylight::Text(index, Core::g_Status.Now);
        if (dark.empty())
            return;

        const float darkWidth = Core::Text(Font::Foot, dark, right, baseline, color, Align::Right, 0.f, 0.5f).width;
        Widgets::Icon(Icons::Icon::Moon, {right - darkWidth - 11, baseline - 5}, 13, color);
    }

    void RoadCardView(const RoadStatus& road, size_t index, float left, float top, float width, float bottom, float onCamera)
    {
        const float textLeft = left + 16;
        const float textRight = left + width - 14;
        const float stripY = top + 70;

        DrawShields(road, textLeft, textRight, top, onCamera);
        Core::Text(Font::OverTitle, road.Name, textLeft, top + 58, Core::Color(Style::Style.Text), Align::Left, textRight - textLeft);

        const D2D1_RECT_F named = DrawConditionStrip(road, textLeft, textRight, stripY);
        DrawTowns(road, textLeft, textRight, stripY, named);
        DrawHeadline(road, textLeft, textRight - textLeft, top + 126, named.right > named.left);
        DrawFooter(road, index, textLeft, textRight, bottom - 13);
    }
}
