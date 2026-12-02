#include "Common.hpp"
#include "QuietView.h"

#include "Functions/NewsFeatures/Headlines/Headlines.h"
#include "Functions/WeatherFeatures/Alerts/Alerts.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"

using namespace UI;
using namespace Features::News;

namespace View::Quiet
{
    static constexpr double MinStorySeconds = 10.0;
    static constexpr double MaxStorySeconds = 20.0;
    static constexpr double BaseSeconds = 4.0;     // to notice a new story
    static constexpr double SecondsPerChar = 0.05; // then time to read it
    static constexpr size_t MaxWarnings = 2;
    static constexpr float WarningRow = 32.f;
    static constexpr float TagBaseline = 22.f;     // the outlet, under the header or the warnings
    static constexpr float HeadlineBaseline = 46.f;
    static constexpr float HeadlineLine = 26.f;
    static constexpr size_t HeadlineLines = 2;
    static constexpr float SummaryGap = 24.f; // last headline line to first summary line
    static constexpr float SummaryLine = 22.f;
    static constexpr float BottomPad = 14.f;
    static constexpr float ProgressInset = 8.f; // the time-left line, above the panel's bottom edge

    // One story at a time per language, so each gets its own turn while that language is up.
    struct StoryState
    {
        size_t Index = 0;
        double Shown = 0; // seconds on screen so far
        float Alpha = 1.f;
        bool Leaving = false;
    };

    static StoryState s_Story[2];

    void NextStory()
    {
        for (StoryState& state : s_Story)
            state.Leaving = true;
    }

    static double StorySeconds(const Headline& story)
    {
        const double chars = static_cast<double>(story.Title.size() + story.Summary.size());
        return std::clamp(BaseSeconds + chars * SecondsPerChar, MinStorySeconds, MaxStorySeconds);
    }

    // Word-wraps into at most `maxLines`; the last line keeps the rest and trims with an ellipsis.
    static std::vector<std::wstring> Wrap(Font font, const std::wstring& text, float width, size_t maxLines)
    {
        std::vector<std::wstring> lines;
        std::wstring rest = text;
        while (lines.size() + 1 < maxLines && Core::TextWidth(font, rest) > width)
        {
            size_t split = std::wstring::npos;
            for (size_t space = rest.find(L' '); space != std::wstring::npos; space = rest.find(L' ', space + 1))
            {
                if (Core::TextWidth(font, rest.substr(0, space)) > width)
                    break;
                split = space;
            }
            if (split == std::wstring::npos)
                break;
            lines.push_back(rest.substr(0, split));
            rest = rest.substr(split + 1);
        }
        if (!rest.empty() && maxLines > 0)
            lines.push_back(rest);
        return lines;
    }

    // WEATHER  Freezing rain warning · Timmins - Cochrane · until 18:00
    static float DrawWarnings(float left, float right, float top)
    {
        const Style::StyleConfig& style = Style::Style;
        float y = top;
        size_t shown = 0;
        for (const auto& alert : Features::Weather::Alerts::Active)
        {
            if (alert.Airports.empty() || shown == MaxWarnings)
                continue;

            std::wstring text = Features::Weather::Alerts::NameOf(alert) + L"  ·  " + Features::Weather::Alerts::AreaOf(alert);
            if (alert.Ends > 0)
                text += Lang::T(L"  ·  until ", L"  ·  jusqu'à ") + FormatHHMM(alert.Ends);
            const D2D1_COLOR_F tone = Style::ToneColor(Features::Weather::Alerts::ToneOf(alert));
            const float tagWidth = Core::Text(Font::HeroLabel, Lang::T(L"WEATHER", L"MÉTÉO"), left, y + 22.f, tone, Align::Left, 0.f, 2.f).width;
            Core::Text(Font::HeroText, text, left + tagWidth + 14.f, y + 22.f, Core::Color(style.Text), Align::Left, right - left - tagWidth - 14.f);
            y += WarningRow;
            Core::HLine(left, right, y, Core::Color(style.Border));
            ++shown;
        }
        return y;
    }

    // HEADLINES ─────────────────────────────── 3 / 16
    // CP24
    // World juniors likely to go ahead in Canada, despite
    // Russian, Belarusian athlete ban: expert
    // The summary from the feed, as many lines as fit.
    // ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━  (time left on this story)
    void HeadlinesView(D2D1_RECT_F panel)
    {
        const Style::StyleConfig& style = Style::Style;
        const auto& stories = Headlines::Latest.Headlines[Lang::Fr() ? 1 : 0];
        StoryState& state = s_Story[Lang::Fr() ? 1 : 0];
        if (!stories.empty())
            state.Index %= stories.size();

        const std::wstring position = stories.size() > 1 ? std::to_wstring(state.Index + 1) + L" / " + std::to_wstring(stories.size()) : L"";
        DrawPanel(panel, Lang::T(L"Headlines", L"À la une"), style.Info, position);

        const float left = panel.left + PanelPadding;
        const float right = panel.right - PanelPadding;
        const float top = DrawWarnings(left, right, panel.top + PanelHeaderHeight);
        if (stories.empty())
        {
            if (top == panel.top + PanelHeaderHeight)
                Core::Text(Font::HeroText, Lang::T(L"Headlines are unavailable right now.", L"Les nouvelles sont indisponibles pour l'instant."),
                           left, top + 38.f, Core::Color(style.TextSoft), Align::Left, right - left);
            return;
        }

        // The story stays its turn, fades out, and the next one fades in.
        const Headline& story = stories[state.Index];
        const double seconds = StorySeconds(story);
        state.Shown += Core::g_Status.DeltaTime;
        if (state.Shown >= seconds && stories.size() > 1)
            state.Leaving = true;
        state.Alpha = Animation::Ease(state.Alpha, state.Leaving ? 0.f : 1.f, Animation::g_AnimationStyle.TextFade);
        if (state.Leaving && state.Alpha < 0.02f)
        {
            state.Index = (state.Index + 1) % stories.size();
            state.Shown = 0;
            state.Leaving = false;
        }
        const float alpha = state.Alpha;

        const float width = right - left;
        Core::Text(Font::HeroLabel, Lang::Upper(story.Source), left, top + TagBaseline, Core::Color(style.Info, alpha), Align::Left, width, 2.f);

        float baseline = top + HeadlineBaseline;
        for (const std::wstring& line : Wrap(Font::HeroCount, story.Title, width, HeadlineLines))
        {
            Core::Text(Font::HeroCount, line, left, baseline, Core::Color(style.Text, alpha), Align::Left, width);
            baseline += HeadlineLine;
        }

        const float summaryTop = baseline - HeadlineLine + SummaryGap;
        const float lastBaseline = panel.bottom - BottomPad;
        if (!story.Summary.empty() && summaryTop <= lastBaseline)
        {
            const size_t lines = static_cast<size_t>((lastBaseline - summaryTop) / SummaryLine) + 1;
            float y = summaryTop;
            for (const std::wstring& line : Wrap(Font::HeroText, story.Summary, width, lines))
            {
                Core::Text(Font::HeroText, line, left, y, Core::Color(style.TextSoft, alpha), Align::Left, width);
                y += SummaryLine;
            }
        }

        if (stories.size() > 1)
        {
            const float y = Core::Snap(panel.bottom - ProgressInset);
            const float done = static_cast<float>(std::min(state.Shown / seconds, 1.0));
            Core::HLine(left, right, y, Core::Color(style.Border));
            Core::RectFilled({left, y - 1.f, left + width * done, y + 1.f}, Core::Color(style.Info, 0.6f));
        }
    }
}
