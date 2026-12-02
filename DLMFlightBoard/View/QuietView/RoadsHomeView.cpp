#include "Common.hpp"
#include "QuietView.h"

#include "FileManager/Settings.h"
#include "Functions/RoadFeatures/Conditions/Conditions.h"
#include "Functions/RoadFeatures/Daylight/Daylight.h"
#include "Functions/RoadFeatures/Summary/RoadSummary.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Card/Card.h"
#include "UI/Widgets/Highlight/Highlight.h"
#include "UI/Widgets/Icon/Icon.h"
#include "View/RoadsView/RoadsView.h"

using namespace UI;
using namespace Features::Roads;

namespace View::Quiet
{
    using Roads::DrawRoadText;
    using Roads::ScrollingText;

    static constexpr size_t MaxRows = 5;
    static constexpr float RowHeight = 54.f;
    static constexpr double PageSeconds = 14.0;
    static constexpr double CameraSeconds = 10.0;
    static constexpr double CameraMaxAge = 15 * 60.0;
    static constexpr float CameraHeight = 146.f;
    static constexpr float CameraFillSlack = 40.f; // leftover below the camera it may grow into
    static constexpr float MinCameraHeight = 104.f;
    static constexpr float AdvisoryHeight = 94.f;

    struct RoadScroll
    {
        ScrollingText Headline;
        ScrollingText Note;
    };

    // Keep each language's place when the board changes language or flips to another page of roads.
    static std::vector<RoadScroll> s_RoadScroll[2];
    static Animation::TypewriterTransition s_AdvisoryTitle[2];
    static Animation::TypewriterTransition s_AdvisoryFirstLine[2];
    static ScrollingText s_AdvisoryTail[2];
    static ScrollingText s_CameraLocation[2];
    static Animation::TypewriterTransition s_CameraContext[2];
    static Animation::TypewriterTransition s_CameraSnapshot[2];

    static void DrawTypedText(Animation::TypewriterTransition& writer, Font font, const std::wstring& text, float left, float width,
                              float baseline, D2D1_COLOR_F color)
    {
        writer.Set(text);
        Core::Text(font, writer.Visible(), left, baseline, Core::Fade(color, writer.Alpha()), Align::Left, width);
    }

    static void DrawRoad(const RoadStatus& road, RoadScroll& scroll, size_t index, float left, float right, float top)
    {
        const Style::StyleConfig& style = Style::Style;
        const D2D1_COLOR_F accent = Roads::RoadAccent(road);
        const Summary::Headline headline = Summary::HeadlineOf(road, false);
        const float width = right - left;
        const float baseline = top + 23.f;

        const float nameX = Roads::DrawShields(road, left, right, top - 6.f, 0.f) + 4.f;
        scroll.Headline.Writer.Set(headline.Head);
        const float stateWidth = std::min(std::ceil(Core::TextWidth(Font::OverTitle, scroll.Headline.Writer.Text())), width * 0.40f);
        const float stateX = right - stateWidth;
        const float nameWidth = stateX - 29.f - nameX;
        if (nameWidth > 0)
            Core::Text(Font::HeroText, road.Name, nameX, baseline, Core::Color(style.Text), Align::Left, nameWidth);

        Widgets::Icon(Roads::ConditionIcon(road), {stateX - 14.f, baseline - 6.f}, 17.f, Core::Fade(accent, scroll.Headline.Writer.Alpha()));
        const D2D1_COLOR_F stateColor = road.Level < 0 && !Summary::HasIncident(road) ? Core::Color(style.TextSoft) : accent;
        DrawRoadText(scroll.Headline, Font::OverTitle, {stateX, top + 2.f, right, top + 29.f}, baseline,
                     stateColor, Align::Right);

        const std::wstring dark = Daylight::Text(index, Core::g_Status.Now);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        const float darkWidth = Core::Text(Font::Foot, dark, right, top + 44.f, soft, Align::Right, width * 0.35f).width;
        const float stripRight = darkWidth > 0 ? right - darkWidth - 38.f : right;
        if (darkWidth > 0)
            Widgets::Icon(Icons::Icon::Moon, {right - darkWidth - 12.f, top + 39.f}, 12.f, soft);

        const std::wstring& event = road.EventDescription[Lang::Fr() ? 1 : 0];
        const std::wstring& note = !event.empty() ? event : (headline.Note1.empty() ? headline.Note2 : headline.Note1);
        scroll.Note.Writer.Set(note);
        if (DrawRoadText(scroll.Note, Font::Foot, {left, top + 28.f, stripRight, top + 52.f}, top + 44.f, soft))
            return;

        Core::PushClip({left, top + 31.f, stripRight, top + 47.f});
        Roads::DrawConditionStrip(road, left, stripRight, top + 36.f, false);
        Core::PopClip();
    }

    static const std::wstring& AdvisoryText(const RoadStatus& road, int language)
    {
        if (!road.EventDescription[language].empty())
            return road.EventDescription[language];
        return road.Level == 4 ? road.Where[language] : road.Incident[language];
    }

    static const RoadCamera* PickCamera(const RoadSnapshot& roads, size_t first, size_t end, int language)
    {
        if (!Config::g_Settings.RoadCameras)
            return nullptr;

        const double now = AppClock::RealNow();
        std::vector<const RoadCamera*> cameras;
        std::vector<const RoadCamera*> advisories;
        for (const RoadCamera& camera : roads.Cameras)
        {
            if (camera.Route < 0 || static_cast<size_t>(camera.Route) < first || static_cast<size_t>(camera.Route) >= end ||
                !camera.Jpeg || camera.Jpeg->empty() || camera.Fetched <= 0 || now - camera.Fetched > CameraMaxAge)
                continue;

            cameras.push_back(&camera);
            if (!AdvisoryText(roads.Routes[camera.Route], language).empty())
                advisories.push_back(&camera);
        }
        if (cameras.empty())
            return nullptr;

        const size_t turn = static_cast<size_t>(std::max(Core::g_Status.Now, 0.0) / CameraSeconds);
        if (advisories.empty())
            return cameras[turn % cameras.size()];
        // Give advisories every other turn while still showing cameras on the other routes.
        return turn % 2 == 0 ? advisories[(turn / 2) % advisories.size()] : cameras[(turn / 2) % cameras.size()];
    }

    static bool DrawCamera(const RoadCamera& camera, const RoadStatus& road, D2D1_RECT_F footer, int language)
    {
        const Style::StyleConfig& style = Style::Style;
        const float imageHeight = footer.bottom - footer.top - 16.f;
        const D2D1_RECT_F frame{footer.left, footer.top + 8.f, footer.left + imageHeight * (16.f / 9.f), footer.bottom - 8.f};
        if (!Roads::DrawCameraSnapshot(camera, frame))
            return false;
        Core::Border(frame, Core::Color(style.Border));

        const float left = frame.right + 16.f;
        const float width = footer.right - left;
        const float top = (footer.top + footer.bottom - 88.f) / 2;
        const D2D1_COLOR_F accent = Core::Color(style.Aurora);
        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        Widgets::Icon(Icons::Icon::Camera, {left + 8.f, top + 11.f}, 16.f, accent);
        Core::Text(Font::OverTitle, Lang::T(L"Road Camera", L"Caméra routière"), left + 23.f, top + 16.f, accent, Align::Left, width - 23.f);
        const std::wstring& location = camera.Location[language];
        const std::wstring& caption = location.empty() ? road.Name : location;
        ScrollingText& scrolling = s_CameraLocation[language];
        scrolling.Writer.Set(caption);
        const Font font = Core::TextWidth(Font::HeroCount, scrolling.Writer.Text()) <= width ? Font::HeroCount : Font::OverTitle;
        DrawRoadText(scrolling, font, {left, top + 21.f, footer.right, top + 47.f}, top + 42.f, Core::Color(style.Text));

        std::wstring context = location.empty() ? L"" : road.Name;
        if (!camera.Direction[language].empty())
        {
            if (!context.empty())
                context += L"  ·  ";
            context += camera.Direction[language];
        }
        DrawTypedText(s_CameraContext[language], Font::OverText, context, left, width, top + 65.f, soft);
        const std::wstring captured = Lang::T(L"Snapshot ", L"Image de ") + FormatHHMM(camera.Fetched);
        DrawTypedText(s_CameraSnapshot[language], Font::OverText, captured, left, width, top + 87.f, soft);
        return true;
    }

    static void DrawAdvisory(const RoadStatus& road, D2D1_RECT_F footer, int language)
    {
        const Style::StyleConfig& style = Style::Style;
        const std::wstring& description = AdvisoryText(road, language);
        const float width = footer.right - footer.left;
        const std::wstring title = Lang::T(L"Road Advisory", L"Avis routier") + (L"  ·  " + road.Name);
        DrawTypedText(s_AdvisoryTitle[language], Font::HeroText, title, footer.left, width, footer.top + 24.f, Roads::RoadAccent(road));

        size_t split = description.size();
        if (Core::TextWidth(Font::OverText, description) > width)
        {
            split = description.rfind(L' ');
            while (split != std::wstring::npos && split > 0 && Core::TextWidth(Font::OverText, description.substr(0, split)) > width)
                split = description.rfind(L' ', split - 1);
        }

        const D2D1_COLOR_F soft = Core::Color(style.TextSoft);
        const std::wstring firstLine = split != std::wstring::npos ? description.substr(0, split) : L"";
        DrawTypedText(s_AdvisoryFirstLine[language], Font::OverText, firstLine, footer.left, width, footer.top + 51.f, soft);
        std::wstring tail;
        if (split == std::wstring::npos || split == 0)
            tail = description;
        else if (split < description.size())
            tail = description.substr(split + 1);
        ScrollingText& scrolling = s_AdvisoryTail[language];
        scrolling.Writer.Set(tail);
        DrawRoadText(scrolling, Font::OverText, {footer.left, footer.top + 55.f, footer.right, footer.top + 80.f}, footer.top + 72.f, soft);
    }

    float RoadsHomeView(D2D1_RECT_F panel)
    {
        if (!Conditions::Enabled())
            return panel.top;

        const Style::StyleConfig& style = Style::Style;
        const RoadSnapshot& roads = Conditions::Latest;
        const int language = Lang::Fr() ? 1 : 0;
        auto& scroll = s_RoadScroll[language];
        scroll.resize(roads.Routes.size());
        const size_t count = std::min(roads.Routes.size(), MaxRows);
        const float top = panel.top;
        const float rowsBottom = top + PanelHeaderHeight + std::max(63.f, RowHeight * static_cast<float>(count) + 2.f);
        const float footerSpace = panel.bottom - rowsBottom;
        const double now = Core::g_Status.Now;
        const size_t pages = (roads.Routes.size() + MaxRows - 1) / MaxRows;
        const size_t page = pages > 1 ? static_cast<size_t>(std::max(now, 0.0) / PageSeconds) % pages : 0;
        const size_t first = page * MaxRows;
        const size_t end = std::min(first + MaxRows, roads.Routes.size());
        const RoadCamera* camera = footerSpace >= MinCameraHeight ? PickCamera(roads, first, end, language) : nullptr;
        const RoadStatus* advisory = nullptr;
        if (footerSpace >= AdvisoryHeight)
        {
            for (size_t i = first; i < end; ++i)
            {
                const RoadStatus& road = roads.Routes[i];
                if (!AdvisoryText(road, language).empty() && (!advisory || road.Level > advisory->Level))
                    advisory = &road;
            }
        }
        // A camera takes a little leftover space too, so the card ends level with the left column.
        const float cameraHeight = footerSpace < CameraHeight + CameraFillSlack ? footerSpace : CameraHeight;
        const float footerHeight = camera ? cameraHeight : advisory ? AdvisoryHeight : 0.f;
        panel.bottom = rowsBottom + footerHeight;

        std::wstring source = L"Ontario 511";
        if (roads.Updated > 0)
        {
            source += roads.Error.empty() ? L"  ·  " : Lang::T(L"  ·  Last Report ", L"  ·  Dernier rapport ");
            source += FormatHHMM(roads.Updated);
        }
        if (pages > 1)
            source += L"  ·  " + std::to_wstring(page + 1) + L"/" + std::to_wstring(pages);
        DrawPanel(panel, Lang::T(L"Roads Home", L"Routes du retour"), roads.Error.empty() ? style.Aurora : style.Warn, source);

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        if (count == 0)
        {
            const std::wstring message = roads.Error.empty() ? Lang::T(L"Waiting for road conditions.", L"En attente des conditions routières.")
                                                             : Lang::T(L"Road conditions are unavailable.", L"Les conditions routières sont indisponibles.");
            Core::Text(Font::HeroText, message, left, top + 83.f, Core::Color(style.TextSoft), Align::Left, right - left);
            return panel.bottom;
        }

        const D2D1_RECT_F footer{left, rowsBottom, right, panel.bottom};
        const bool showingCamera = camera && DrawCamera(*camera, roads.Routes[camera->Route], footer, language);
        Daylight::Update(now);
        float rowTop = top + PanelHeaderHeight;
        for (size_t i = first; i < end; ++i)
        {
            if (showingCamera && i == static_cast<size_t>(camera->Route))
            {
                const D2D1_RECT_F highlight{Core::Snap(left - 8.f), Core::Snap(rowTop + 3.f),
                                           Core::Snap(right + 8.f), Core::Snap(rowTop + RowHeight - 3.f)};
                Widgets::Highlight(highlight, 1.f);
                Widgets::LeftAccent(highlight, Widgets::g_HighlightStyle.Rounding, Widgets::g_CardStyle.AccentBar, Core::Color(style.Aurora));
            }
            DrawRoad(roads.Routes[i], scroll[i], i, left, right, rowTop);
            rowTop += RowHeight;
            if (i + 1 < end)
                Core::HLine(left, right, rowTop, Core::Color(style.Border));
        }
        if (footerHeight <= 0.f)
            return panel.bottom;

        Core::HLine(left, right, rowsBottom, Core::Color(style.Border));
        if (showingCamera)
            return panel.bottom;
        if (advisory)
            DrawAdvisory(*advisory, footer, language);
        else
            Core::Text(Font::HeroText, Lang::T(L"Camera image unavailable.", L"Image de la caméra indisponible."), left, rowsBottom + 44.f,
                       Core::Color(style.TextSoft), Align::Left, right - left);
        return panel.bottom;
    }
}
