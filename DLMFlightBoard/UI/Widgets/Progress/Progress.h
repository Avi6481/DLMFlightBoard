#pragma once
#include "ProgressStyle.h"

namespace UI::Widgets
{
    // ━━━━━━✈─────────●  How far along its route a flight is (`value` 0..1).
    void Progress(float x0, float x1, float y, float value, D2D1_COLOR_F color, float alpha);

    // The main card's bar. `estimated` draws the aircraft dashed: its position is worked out, not seen.
    void ProgressLarge(float x0, float x1, float y, float value, D2D1_COLOR_F color, float alpha, bool estimated);
}
