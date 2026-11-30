#pragma once
#include "Functions/Globals/Tone.h"

namespace UI::Style
{
    // The features say what a colour means; these say which colour that is.
    D2D1_COLOR_F ToneColor(Features::Tone tone, float alpha = 1.f);
    D2D1_COLOR_F RoadColor(int level, float alpha = 1.f); // 511's scale: 0 bare ... 4 closed
}
