#pragma once
#include "UI/FontManager/FontManager.h"

namespace UI
{
    enum class Align
    {
        Left,
        Center,
        Right
    };
}

namespace UI::Core
{
    // `x` is the left edge, the middle or the right edge depending on `align`; `baseline` is where
    // the letters sit. Text wider than `maxWidth` (when given) ends in an ellipsis; `spacing` is
    // extra space between letters. Returns the size it took.
    D2D1_SIZE_F Text(Font font, const std::wstring& text, float x, float baseline, D2D1_COLOR_F color, Align align = Align::Left,
                     float maxWidth = 0.f, float spacing = 0.f);
    float TextWidth(Font font, const std::wstring& text, float spacing = 0.f);

    void TrimTextCache(); // forgets layouts nothing has drawn for a while
}
