#include "Common.hpp"
#include "Widget.h"

namespace UI::Widgets
{
    static float s_Left = 0.f;
    static float s_Right = 0.f;
    static float s_Bottom = 0.f;
    static float s_Cursor = 0.f;

    void BeginColumn(float left, float right, float top, float bottom)
    {
        s_Left = left;
        s_Right = right;
        s_Bottom = bottom;
        s_Cursor = top;
    }

    WidgetData Begin(float height)
    {
        WidgetData data;
        data.X = s_Left;
        data.Y = s_Cursor;
        data.Width = s_Right - s_Left;
        data.Height = height;

        s_Cursor += height;
        return data;
    }

    void Space(float height)
    {
        s_Cursor += height;
    }

    float Cursor()
    {
        return s_Cursor;
    }

    void SetCursor(float y)
    {
        s_Cursor = y;
    }

    float Remaining()
    {
        return s_Bottom - s_Cursor;
    }

    size_t RowsThatFit(float rowHeight, float headerHeight)
    {
        return static_cast<size_t>(std::max(0.f, std::floor((Remaining() - headerHeight) / rowHeight)));
    }

    float ColumnLeft()
    {
        return s_Left;
    }

    float ColumnRight()
    {
        return s_Right;
    }

    float ColumnWidth()
    {
        return s_Right - s_Left;
    }

    float ColumnBottom()
    {
        return s_Bottom;
    }

    void SetColumnBottom(float y)
    {
        s_Bottom = y;
    }
}
