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
    static constexpr double MaxLongStorySeconds = 40.0; // a summary that has to scroll
    static constexpr double BaseSeconds = 4.0;          // to notice a new story
    static constexpr double SecondsPerChar = 0.05;      // then time to read it
    static constexpr double ScrollFrom = 0.45;          // share of the story's time before the summary starts to move
    static constexpr double TailSeconds = 3.0;          // the end of the summary stays still before the next story
    static constexpr double MaxScrollSpeed = 12.0;      // DIPs a second, slow enough to keep reading
    static constexpr size_t MaxSummaryLines = 40;
    static constexpr float EdgeAlpha = 0.35f;           // a line half out of view, so it is clear there is more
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

        // The wrapped story, kept until the story or the width changes.
        std::wstring WrappedTitle;
        float WrappedWidth = 0;
        std::vector<std::wstring> TitleLines, SummaryLines;
    };

    static StoryState s_Story[2];

    void NextStory()
    {
        for (StoryState& state : s_Story)
            state.Leaving = true;
    }

    // Reading time; a summary that scrolls `overflow` DIPs gets longer, so it never moves too fast.
    static double StorySeconds(const Headline& story, float overflow)
    {
        const double chars = static_cast<double>(story.Title.size() + story.Summary.size());
        const double read = BaseSeconds + chars * SecondsPerChar;
        if (overflow <= 0.f)
            return std::clamp(read, MinStorySeconds, MaxStorySeconds);
        const double scrolling = (overflow / MaxScrollSpeed + TailSeconds) / (1.0 - ScrollFrom);
        return std::clamp(std::max(read, scrolling), MinStorySeconds, MaxLongStorySeconds);
    }

    // How far the summary has moved up: still, then an eased glide, then still at the end.
    static float ScrollOffset(double shown, double seconds, float overflow)
    {
        if (overflow <= 0.f)
            return 0.f;
        const double start = seconds * ScrollFrom;
        const double end = seconds - TailSeconds;
        const double t = std::clamp((shown - start) / std::max(1.0, end - start), 0.0, 1.0);
        return overflow * static_cast<float>(t * t * (3.0 - 2.0 * t));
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

        const Headline& story = stories[state.Index];
        const float width = right - left;
        if (state.WrappedTitle != story.Title || state.WrappedWidth != width)
        {
            state.WrappedTitle = story.Title;
            state.WrappedWidth = width;
            state.TitleLines = Wrap(Font::HeroCount, story.Title, width, HeadlineLines);
            state.SummaryLines = story.Summary.empty() ? std::vector<std::wstring>{} : Wrap(Font::HeroText, story.Summary, width, MaxSummaryLines);
        }

        // The summary area: whatever is left under the headline. A longer summary scrolls up through it.
        const float titleLines = static_cast<float>(std::max<size_t>(state.TitleLines.size(), 1));
        const float summaryTop = top + HeadlineBaseline + HeadlineLine * (titleLines - 1.f) + SummaryGap;
        const float lastBaseline = panel.bottom - BottomPad;
        const size_t fits = summaryTop <= lastBaseline ? static_cast<size_t>((lastBaseline - summaryTop) / SummaryLine) + 1 : 0;
        const float overflow = state.SummaryLines.size() > fits && fits > 0 ? (state.SummaryLines.size() - fits) * SummaryLine : 0.f;
        const float summaryBottom = summaryTop + SummaryLine * (fits > 0 ? fits - 1 : 0); // the last line that fits

        // The story stays its turn, fades out, and the next one fades in.
        const double seconds = StorySeconds(story, overflow);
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

        Core::Text(Font::HeroLabel, Lang::Upper(story.Source), left, top + TagBaseline, Core::Color(style.Info, alpha), Align::Left, width, 2.f);

        float baseline = top + HeadlineBaseline;
        for (const std::wstring& line : state.TitleLines)
        {
            Core::Text(Font::HeroCount, line, left, baseline, Core::Color(style.Text, alpha), Align::Left, width);
            baseline += HeadlineLine;
        }

        if (fits > 0 && !state.SummaryLines.empty())
        {
            // Where text is hidden (below at first, above once it has moved), the edge line fades.
            const float scroll = ScrollOffset(state.Shown, seconds, overflow);
            const bool moreAbove = scroll > 0.5f;
            const bool moreBelow = scroll < overflow - 0.5f;
            Core::PushClip({left, summaryTop - SummaryLine + 5.f, right, std::min(summaryBottom + 7.f, panel.bottom - ProgressInset - 1.f)});
            float y = summaryTop - scroll;
            for (const std::wstring& line : state.SummaryLines)
            {
                float edge = 1.f;
                if (moreBelow)
                    edge = std::min(edge, EdgeAlpha + (1.f - EdgeAlpha) * (summaryBottom - y) / SummaryLine);
                if (moreAbove)
                    edge = std::min(edge, EdgeAlpha + (1.f - EdgeAlpha) * (y - summaryTop) / SummaryLine);
                if (edge > 0.f)
                    Core::Text(Font::HeroText, line, left, y, Core::Color(style.TextSoft, alpha * std::min(edge, 1.f)), Align::Left, width);
                y += SummaryLine;
            }
            Core::PopClip();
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
