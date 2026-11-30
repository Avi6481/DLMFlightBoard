#pragma once

namespace UI::Widgets
{
    // The space a widget or a section draws in.
    struct WidgetData
    {
        float X;
        float Y;
        float Width;
        float Height;

        float Right() const
        {
            return X + Width;
        }
        float Bottom() const
        {
            return Y + Height;
        }
    };

    // A view lays its sections out top to bottom in a column: each Begin() takes the next strip.
    void BeginColumn(float left, float right, float top, float bottom);
    WidgetData Begin(float height);
    void Space(float height);

    float Cursor(); // where the next strip starts
    void SetCursor(float y);
    float Remaining(); // room left above the column's bottom
    size_t RowsThatFit(float rowHeight, float headerHeight = 0.f);

    float ColumnLeft();
    float ColumnRight();
    float ColumnWidth();
    float ColumnBottom();
    void SetColumnBottom(float y); // something pinned to the bottom took the space below `y`
}
