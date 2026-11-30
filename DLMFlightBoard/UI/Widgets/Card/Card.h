#pragma once
#include "CardStyle.h"

namespace UI::Widgets
{
    // Drawn in this order: shadow, fill, a 1 px border inside the edge, then the accent.
    void Card(D2D1_RECT_F rect, D2D1_COLOR_F fill, D2D1_COLOR_F accent, float alpha = 1.f, bool shadow = false);

    // Full card height, flush left, bending with the rounded corners.
    void LeftAccent(D2D1_RECT_F card, float rounding, float thickness, D2D1_COLOR_F color);
}
