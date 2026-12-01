#pragma once
#include "BreakStyle.h"
#include "UI/Widgets/Core/Widget.h"

namespace UI::Widgets
{
    // OVERHEAD NOW ────────────────────── WITHIN 150 NM
    // A small grey label, then a faint line from it to `right` (or to the text on the right).
    void Break(const std::wstring& label, float x, float right, float baseline, const std::wstring& rightText = L"", float alpha = 1.f);

    // The same as the next thing in the column; the section's rows follow it.
    WidgetData Break(const std::wstring& label, const std::wstring& rightText = L"");
}
