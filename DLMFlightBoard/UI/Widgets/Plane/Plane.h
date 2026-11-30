#pragma once

namespace UI::Widgets
{
    bool InitializePlane();
    void ReleasePlane();

    // The board's aircraft: a top-down airliner, about 28 x 29 DIPs at scale 1, nose up at 0 degrees.
    // `outline` puts a dark edge around it (on the map); `dashed` draws it hollow for a position
    // that is worked out rather than seen.
    void Plane(D2D1_POINT_2F at, float angleDeg, float scale, D2D1_COLOR_F fill, bool outline = false, bool dashed = false, float alpha = 1.f);

    namespace PlaneHeading
    {
        inline constexpr float Climbing = 45.f;
        inline constexpr float Level = 90.f;
        inline constexpr float Descending = 135.f;
    }
}
