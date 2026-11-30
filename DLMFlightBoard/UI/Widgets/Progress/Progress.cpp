#include "Common.hpp"
#include "Progress.h"

#include "UI/Core/Draw.h"
#include "UI/Widgets/Plane/Plane.h"

namespace UI::Widgets
{
    static float Bar(float x0, float x1, float y, float value, float thickness, D2D1_COLOR_F fill, float alpha)
    {
        const float half = thickness * 0.5f;
        const float fillX = x0 + (x1 - x0) * std::clamp(value, 0.f, 1.f);

        Core::RectFilled({x0, y - half, x1, y + half}, Core::Color(g_ProgressStyle.Track, alpha), half);
        Core::RectFilled({x0, y - half, fillX, y + half}, fill, half);
        return fillX;
    }

    void Progress(float x0, float x1, float y, float value, D2D1_COLOR_F color, float alpha)
    {
        const ProgressStyle& S = g_ProgressStyle;

        const float fillX = Bar(x0, x1, y, value, S.Thickness, Core::Fade(color, S.FillAlpha * alpha), alpha);
        Core::CircleFilled({x1, y}, S.EndRadius, Core::Color(S.End, alpha));
        Plane({fillX, y}, PlaneHeading::Level, S.PlaneScale, color, false, false, alpha);
    }

    void ProgressLarge(float x0, float x1, float y, float value, D2D1_COLOR_F color, float alpha, bool estimated)
    {
        const ProgressStyle& S = g_ProgressStyle;

        const float fillX = Bar(x0, x1, y, value, S.LargeThickness, Core::Fade(color, S.LargeFillAlpha * alpha), alpha);
        Core::CircleFilled({x1, y}, S.LargeEndRadius, Core::Fade(color, alpha));
        Plane({fillX, y}, PlaneHeading::Level, S.LargePlaneScale, color, true, estimated, alpha);
    }
}
