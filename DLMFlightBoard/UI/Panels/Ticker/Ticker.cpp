#include "Common.hpp"
#include "Ticker.h"
#include "TickerStyle.h"

#include "Functions/NewsFeatures/Ticker/TickerItems.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Badge/Badge.h"

namespace UI::Panels
{
    static constexpr float Bleed = 4.f;

    // An item is laid out once, in the language of the moment it enters on the right, and keeps
    // it: nothing changes language while someone is reading it.
    struct Segment
    {
        std::wstring Tag;
        std::wstring Text;
        Features::Tone Tone = Features::Tone::Accent;
        float X = 0.f;
        float Width = 0.f;
        float TagWidth = 0.f;
    };

    static std::vector<Segment> s_Segments;
    static double s_Offset = 0;
    static size_t s_NextItem = 0;
    static bool s_Primed = false;
    static ComPtr<ID2D1LinearGradientBrush> s_Fade;

    void InitializeTicker()
    {
        s_Segments.clear();
        s_Offset = 0;
        s_NextItem = 0;
        s_Primed = false;
        s_Fade.Reset();
    }

    void ReleaseTicker()
    {
        s_Fade.Reset();
    }

    static void Scroll(float width)
    {
        const TickerStyle& S = g_TickerStyle;

        s_Offset += static_cast<double>(S.Speed) * Core::g_Status.DeltaTime;

        while (!s_Segments.empty() && s_Segments.front().X + s_Segments.front().Width - s_Offset < 0)
            s_Segments.erase(s_Segments.begin());

        for (int guard = 0; guard < 8; ++guard)
        {
            // The very first item starts near the left so the bar is full from the start; after
            // that items always enter from the right edge.
            float edge = static_cast<float>(s_Offset) + 48;
            if (!s_Segments.empty())
                edge = s_Segments.back().X + s_Segments.back().Width;
            else if (s_Primed)
                edge = static_cast<float>(s_Offset) + width;

            if (edge - static_cast<float>(s_Offset) > width + 40)
                break;

            const std::vector<Features::News::Ticker::Item> items = Features::News::Ticker::Items();
            if (items.empty())
                break;

            const Features::News::Ticker::Item& item = items[s_NextItem++ % items.size()];
            Segment segment;
            segment.Tag = item.Tag;
            segment.Text = item.Text;
            segment.Tone = item.Tone;
            segment.TagWidth = Core::TextWidth(Font::Badge, segment.Tag, 1.5f) + S.TagPaddingX * 2;
            segment.X = edge;
            segment.Width = segment.TagWidth + S.TagGap + Core::TextWidth(Font::Toast, segment.Text) + S.Gap;
            s_Segments.push_back(segment);
            s_Primed = true;
        }

        // Keep positions small (float precision) on a screen that never restarts.
        if (s_Offset > 1e5)
        {
            for (auto& segment : s_Segments)
                segment.X -= static_cast<float>(s_Offset);
            s_Offset = 0;
        }
    }

    static void DrawSegments(const D2D1_RECT_F& bar)
    {
        const TickerStyle& S = g_TickerStyle;
        const float scale = Core::g_Status.Dpi / 96.f;
        const float middle = (bar.top + bar.bottom) / 2;

        Core::PushClip(bar);
        for (const auto& segment : s_Segments)
        {
            const float x = std::round((segment.X - static_cast<float>(s_Offset)) * scale) / scale; // whole device pixels: no shimmer
            if (x > bar.right || x + segment.Width < bar.left)
                continue;

            const D2D1_RECT_F tag{x, middle - S.TagHeight / 2, x + segment.TagWidth, middle + S.TagHeight / 2};
            Widgets::Tag(tag, segment.Tag, Style::ToneColor(segment.Tone), middle + 4.5f, 1.5f);
            Core::Text(Font::Toast, segment.Text, tag.right + S.TagGap, middle + 6, Core::Color(S.Text));
            Core::CircleFilled({x + segment.Width - S.Gap / 2, middle}, 2.5f, Core::Color(S.Separator));
        }
        Core::PopClip();
    }

    static void DrawFades(const D2D1_RECT_F& bar)
    {
        const TickerStyle& S = g_TickerStyle;

        if (!s_Fade)
        {
            D2D1_GRADIENT_STOP stops[2] = {{0.f, Core::Color(S.Background, 1.f)}, {1.f, Core::Color(S.Background, 0.f)}};
            ComPtr<ID2D1GradientStopCollection> collection;
            if (SUCCEEDED(Core::Context()->CreateGradientStopCollection(stops, 2, &collection)))
                Core::Context()->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {1, 0}), collection.Get(), &s_Fade);
        }
        if (!s_Fade)
            return;

        s_Fade->SetStartPoint({bar.left, 0});
        s_Fade->SetEndPoint({bar.left + S.FadeWidth, 0});
        Core::Context()->FillRectangle({bar.left, bar.top + 1, bar.left + S.FadeWidth, bar.bottom}, s_Fade.Get());

        s_Fade->SetStartPoint({bar.right, 0});
        s_Fade->SetEndPoint({bar.right - S.FadeWidth, 0});
        Core::Context()->FillRectangle({bar.right - S.FadeWidth, bar.top + 1, bar.right, bar.bottom}, s_Fade.Get());
    }

    void DrawTicker()
    {
        const TickerStyle& S = g_TickerStyle;
        const D2D1_RECT_F& bar = Style::Layout.Ticker;
        if (bar.bottom - bar.top < 10)
            return;

        Core::RectFilled({bar.left - Bleed, bar.top, bar.right + Bleed, bar.bottom + Bleed}, Core::Color(S.Background));
        Core::HLine(bar.left - Bleed, bar.right + Bleed, bar.top, Core::Color(S.Border));

        Scroll(bar.right - bar.left);
        DrawSegments(bar);
        DrawFades(bar);
    }
}
