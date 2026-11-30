#pragma once

namespace UI::Core
{
    inline D2D1_RECT_F Deflate(D2D1_RECT_F rect, float left, float top, float right, float bottom)
    {
        return {rect.left + left, rect.top + top, rect.right - right, rect.bottom - bottom};
    }

    inline D2D1_RECT_F Deflate(D2D1_RECT_F rect, float amount)
    {
        return Deflate(rect, amount, amount, amount, amount);
    }

    inline bool Overlaps(const D2D1_RECT_F& a, const D2D1_RECT_F& b, float pad = 0.f)
    {
        return !(a.right + pad <= b.left || b.right + pad <= a.left || a.bottom + pad <= b.top || b.bottom + pad <= a.top);
    }

    inline bool Inside(const D2D1_RECT_F& outer, const D2D1_RECT_F& rect)
    {
        return rect.left >= outer.left && rect.right <= outer.right && rect.top >= outer.top && rect.bottom <= outer.bottom;
    }
}
