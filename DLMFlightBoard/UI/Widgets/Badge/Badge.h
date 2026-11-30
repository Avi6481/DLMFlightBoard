#pragma once
#include "BadgeStyle.h"
#include "UI/Core/Text.h"

namespace UI::Widgets
{
    // A few characters in a small rounded box: a highway number, "×3", a ticker tag.
    void Badge(D2D1_RECT_F rect, const std::wstring& text, D2D1_COLOR_F fill, D2D1_COLOR_F textColor, float baseline, float spacing = 0.5f,
               Font font = Font::Badge);

    // The same, tinted with its own colour: the text in `color`, the box a faint wash of it.
    void Tag(D2D1_RECT_F rect, const std::wstring& text, D2D1_COLOR_F color, float baseline, float spacing = 0.5f);
}
