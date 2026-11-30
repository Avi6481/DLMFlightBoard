#include "Common.hpp"
#include "Card.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"

namespace UI::Widgets
{
    // One accent shape per (height, rounding, thickness); cards of the same size share it.
    static std::unordered_map<std::wstring, ComPtr<ID2D1PathGeometry>> s_AccentShapes;

    static ComPtr<ID2D1PathGeometry> BuildAccent(float height, float rounding, float thickness)
    {
        // A band of `thickness` that runs down the card's left edge and wraps both rounded
        // corners with it: the card outline minus the same outline pulled in by `thickness`,
        // kept up to where the corner arcs meet the straight top and bottom edges. Outer and
        // inner arcs share a centre, so the bar bends with the card and ends cleanly.
        ID2D1Factory1* factory = Core::Factory();
        const float width = rounding * 4.f + thickness * 2.f;
        const float innerRounding = std::max(0.f, rounding - thickness);
        const float reach = std::max(rounding, thickness);

        ComPtr<ID2D1RoundedRectangleGeometry> outer, inner;
        ComPtr<ID2D1RectangleGeometry> strip;
        ComPtr<ID2D1PathGeometry> band, accent;
        if (FAILED(factory->CreateRoundedRectangleGeometry(D2D1::RoundedRect({0, 0, width, height}, rounding, rounding), &outer)) ||
            FAILED(factory->CreateRoundedRectangleGeometry(D2D1::RoundedRect({thickness, thickness, width + thickness, height - thickness}, innerRounding, innerRounding), &inner)) ||
            FAILED(factory->CreateRectangleGeometry({0, 0, reach, height}, &strip)) || FAILED(factory->CreatePathGeometry(&band)) ||
            FAILED(factory->CreatePathGeometry(&accent)))
            return nullptr;

        ComPtr<ID2D1GeometrySink> sink;
        band->Open(&sink);
        outer->CombineWithGeometry(inner.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, 0.02f, sink.Get());
        sink->Close();
        sink.Reset();

        accent->Open(&sink);
        band->CombineWithGeometry(strip.Get(), D2D1_COMBINE_MODE_INTERSECT, nullptr, 0.02f, sink.Get());
        sink->Close();
        return accent;
    }

    void LeftAccent(D2D1_RECT_F card, float rounding, float thickness, D2D1_COLOR_F color)
    {
        const float height = card.bottom - card.top;
        if (height <= 0 || thickness <= 0 || color.a <= 0.003f)
            return;

        rounding = std::min(rounding, height * 0.5f);

        wchar_t key[64];
        swprintf_s(key, L"%.2f|%.2f|%.2f", height, rounding, thickness);
        ComPtr<ID2D1PathGeometry>& shape = s_AccentShapes[key];
        if (!shape)
            shape = BuildAccent(height, rounding, thickness);
        if (!shape)
            return;

        Core::PushTransform(D2D1::Matrix3x2F::Translation(Core::Snap(card.left), Core::Snap(card.top)));
        Core::PathFilled(shape.Get(), color);
        Core::PopTransform();
    }

    static void TopAccent(D2D1_RECT_F rect, float rounding, D2D1_COLOR_F color)
    {
        // Clipped to the rounded corners, like the header's accent line.
        ComPtr<ID2D1RoundedRectangleGeometry> outline;
        Core::Factory()->CreateRoundedRectangleGeometry(D2D1::RoundedRect(rect, rounding, rounding), &outline);
        if (!outline)
            return;

        const float thickness = std::max(1.f, std::round(2.f * Core::g_Status.Dpi / 96.f)) * Core::Pixel();
        Core::PushClip({rect.left, rect.top, rect.right, rect.top + thickness});
        Core::PathFilled(outline.Get(), color);
        Core::PopClip();
    }

    void Card(D2D1_RECT_F rect, D2D1_COLOR_F fill, D2D1_COLOR_F accent, float alpha, bool shadow)
    {
        const CardStyle& S = g_CardStyle;
        const float rounding = S.Rounding;
        const float pixel = Core::Pixel();

        rect = {Core::Snap(rect.left), Core::Snap(rect.top), Core::Snap(rect.right), Core::Snap(rect.bottom)};

        if (shadow)
            Core::RectFilled({rect.left + S.ShadowOffset, rect.top + S.ShadowOffset, rect.right + S.ShadowOffset, rect.bottom + S.ShadowOffset},
                             Core::Color(S.Shadow, S.ShadowAlpha * alpha), rounding);

        Core::RectFilled(rect, Core::Fade(fill, alpha), rounding);

        D2D1_COLOR_F border = Core::Color(S.Border, alpha);
        if (S.Accent == CardAccent::Border)
            border = Core::Fade(accent, S.AccentBorderAlpha * alpha);
        else if (S.Accent == CardAccent::TopLine)
            TopAccent(rect, rounding, Core::Fade(accent, alpha));

        Core::Border(rect, border, rounding - pixel * 0.5f);

        // On top of the border: the bar is the card's left edge, so the outline must not cut a seam into it.
        if (S.Accent == CardAccent::LeftBar)
            LeftAccent(rect, rounding, S.AccentBar, Core::Fade(accent, alpha));
    }
}
