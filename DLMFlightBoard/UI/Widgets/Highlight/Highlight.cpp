#include "Common.hpp"
#include "Highlight.h"

#include "UI/Core/Draw.h"

namespace UI::Widgets
{
    void Highlight(D2D1_RECT_F rect, float alpha)
    {
        const HighlightStyle& S = g_HighlightStyle;

        Core::RectFilled(rect, Core::Color(S.Color, S.Fill * alpha), S.Rounding);
        Core::Border(rect, Core::Color(S.Color, S.Border * alpha), S.Rounding);
    }
}
