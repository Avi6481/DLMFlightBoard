#pragma once
#include "PillStyle.h"

namespace UI::Widgets
{
    // A status in a tinted, outlined box: [ ON TIME ]. When the status changes, the old word dims
    // out while the new one fades in: `mix` runs from 0 (just changed) to 1 (settled).
    void Pill(D2D1_RECT_F rect, const std::wstring& text, const std::wstring& previousText, float mix, D2D1_COLOR_F color, float pulse, float alpha,
              bool large = false);

    float PillPulse(float phase = 0.f); // how much an ARRIVING pill is breathing right now
}
