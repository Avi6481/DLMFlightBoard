#include "Common.hpp"
#include "Projection.h"

#include "FileManager/Settings.h"
#include "UI/Core/Rects.h"
#include "UI/Core/Status.h"
#include "UI/Style/Layout.h"
#include "UI/Widgets/Animation/Animation.h"

namespace UI::Map
{
    static constexpr float GlideDone = 0.998f; // close enough: the rest is well under a pixel

    static Geo::LCC s_Projection;
    static MapArea s_Area;
    static MapFit s_From;    // where the glide started
    static MapFit s_Target;  // where it ends
    static MapFit s_Current; // what Project() uses this frame
    static float s_Glide = 1.f;
    static int s_Revision = 0;
    static float s_ScreenX = 0.f;
    static float s_ScreenY = 0.f;

    void InitializeProjection()
    {
        const Config::Settings& settings = Config::g_Settings;

        s_Projection.Init(47.0, -80.0, 44.5, 49.5);
        s_Area = {settings.MapMinLat, settings.MapMaxLat, settings.MapMinLon, settings.MapMaxLon};
    }

    // Room for the notifications along the top and the legend along the bottom.
    static D2D1_RECT_F Inner()
    {
        return Core::Deflate(Style::Layout.Map, 40, 60, 40, 72);
    }

    static MapFit FitOf(const MapArea& area)
    {
        // The area's edges curve once projected, so walk along all four of them.
        double minX = 1e18, maxX = -1e18, minY = 1e18, maxY = -1e18;
        for (int i = 0; i <= 24; ++i)
        {
            const double f = i / 24.0;
            const double lat = area.MinLat + (area.MaxLat - area.MinLat) * f;
            const double lon = area.MinLon + (area.MaxLon - area.MinLon) * f;
            const double edge[4][2] = {{lat, area.MinLon}, {lat, area.MaxLon}, {area.MinLat, lon}, {area.MaxLat, lon}};
            for (const auto& point : edge)
            {
                double x, y;
                s_Projection.Project(point[0], point[1], x, y);
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }

        const D2D1_RECT_F inner = Inner();
        MapFit fit;
        fit.Scale = std::max(1e-6, std::min((inner.right - inner.left) / (maxX - minX), (inner.bottom - inner.top) / (maxY - minY)));
        fit.CenterX = (minX + maxX) / 2;
        fit.CenterY = (minY + maxY) / 2;
        return fit;
    }

    void UpdateProjection()
    {
        const D2D1_RECT_F inner = Inner();
        s_ScreenX = (inner.left + inner.right) / 2;
        s_ScreenY = (inner.top + inner.bottom) / 2;

        s_Target = FitOf(s_Area);
        s_From = s_Target;
        s_Current = s_Target;
        s_Glide = 1.f;
        ++s_Revision;
    }

    bool SetMapArea(const MapArea& area)
    {
        if (area == s_Area)
            return false;

        s_Area = area;
        s_From = s_Current;
        s_Target = FitOf(area);
        s_Glide = 0.f;
        return true;
    }

    // Scale glides on a log curve so zooming out and back in feel the same speed.
    void StepProjection()
    {
        if (s_Glide >= 1.f)
            return;

        const float speed = Animation::g_AnimationStyle.MapGlide;
        s_Glide += (1.f - s_Glide) * (1.f - std::exp(-speed * Core::g_Status.DeltaTime));
        if (s_Glide > GlideDone)
            s_Glide = 1.f;

        const double g = s_Glide;
        s_Current.Scale = std::exp(std::log(s_From.Scale) + (std::log(s_Target.Scale) - std::log(s_From.Scale)) * g);
        s_Current.CenterX = s_From.CenterX + (s_Target.CenterX - s_From.CenterX) * g;
        s_Current.CenterY = s_From.CenterY + (s_Target.CenterY - s_From.CenterY) * g;
        ++s_Revision;
    }

    bool Gliding()
    {
        return s_Glide < 1.f;
    }

    int ProjectionRevision()
    {
        return s_Revision;
    }

    const MapArea& TargetArea()
    {
        return s_Area;
    }

    MapFit TargetFit()
    {
        return s_Target;
    }

    MapFit UseFit(const MapFit& fit)
    {
        const MapFit was = s_Current;
        s_Current = fit;
        return was;
    }

    D2D1::Matrix3x2F FitToScreen(const MapFit& drawnWith)
    {
        const double k = s_Current.Scale / drawnWith.Scale;
        const double dx = s_ScreenX * (1 - k) + (drawnWith.CenterX - s_Current.CenterX) * s_Current.Scale;
        const double dy = s_ScreenY * (1 - k) - (drawnWith.CenterY - s_Current.CenterY) * s_Current.Scale;
        return D2D1::Matrix3x2F(static_cast<float>(k), 0.f, 0.f, static_cast<float>(k), static_cast<float>(dx), static_cast<float>(dy));
    }

    D2D1_POINT_2F Project(double lat, double lon)
    {
        double x, y;
        s_Projection.Project(lat, lon, x, y);
        return {s_ScreenX + static_cast<float>((x - s_Current.CenterX) * s_Current.Scale), s_ScreenY - static_cast<float>((y - s_Current.CenterY) * s_Current.Scale)};
    }

    D2D1_POINT_2F Project(Geo::LL at)
    {
        return Project(at.Lat, at.Lon);
    }

    float ScreenAngle(Geo::LL at, double bearingDeg)
    {
        const D2D1_POINT_2F a = Project(at);
        const D2D1_POINT_2F b = Project(Geo::Destination(at, bearingDeg, 5.0));
        return static_cast<float>(std::atan2(b.x - a.x, -(b.y - a.y)) / Geo::Deg);
    }
}
