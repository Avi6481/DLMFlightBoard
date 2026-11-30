#include "Common.hpp"
#include "Badge.h"

#include "UI/Core/Draw.h"

namespace UI::Widgets
{
    void Badge(D2D1_RECT_F rect, const std::wstring& text, D2D1_COLOR_F fill, D2D1_COLOR_F textColor, float baseline, float spacing, Font font)
    {
        Core::RectFilled(rect, fill, g_BadgeStyle.Rounding);
        Core::Text(font, text, (rect.left + rect.right) / 2, baseline, textColor, Align::Center, 0.f, spacing);
    }

    void Tag(D2D1_RECT_F rect, const std::wstring& text, D2D1_COLOR_F color, float baseline, float spacing)
    {
        Badge(rect, text, Core::Fade(color, g_BadgeStyle.TintAlpha), color, baseline, spacing);
    }
}
