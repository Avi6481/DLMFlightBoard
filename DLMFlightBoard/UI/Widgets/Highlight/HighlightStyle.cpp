#include "Common.hpp"
#include "HighlightStyle.h"

#include "UI/Style/Layout.h"

namespace UI::Widgets
{
    HighlightStyle g_HighlightStyle;

    void InitializeHighlightStyle()
    {
        g_HighlightStyle.Color = 0xFFFFFF;

        g_HighlightStyle.Fill = 22.f / 255.f;
        g_HighlightStyle.Border = 38.f / 255.f;
        g_HighlightStyle.Rounding = Style::Layout.Rounding;
    }
}
