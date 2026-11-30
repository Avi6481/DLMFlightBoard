#pragma once
#include "HighlightStyle.h"

namespace UI::Widgets
{
    // Lifts whatever is under it: the one thing on screen that is "current".
    void Highlight(D2D1_RECT_F rect, float alpha);
}
