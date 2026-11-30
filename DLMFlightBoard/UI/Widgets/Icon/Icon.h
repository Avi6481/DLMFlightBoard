#pragma once
#include "IconShapes.h"

namespace UI::Widgets
{
    void InitializeIcons();
    void ReleaseIcons();

    // A line icon centred on `center`, `size` DIPs across, optionally turned clockwise.
    void Icon(Icons::Icon icon, D2D1_POINT_2F center, float size, D2D1_COLOR_F color, float angleDeg = 0.f);
}
