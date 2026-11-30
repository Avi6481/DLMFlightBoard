#include "Common.hpp"
#include "Projection.h"

#include "FileManager/Settings.h"
#include "UI/Core/Rects.h"
#include "UI/Style/Layout.h"

namespace UI::Map
{
    static Geo::LCC s_Projection;
    static double s_Scale = 1;
    static double s_CenterX = 0;
    static double s_CenterY = 0;
    static float s_ScreenX = 0.f;
    static float s_ScreenY = 0.f;

    void InitializeProjection()
    {
        s_Projection.Init(47.0, -80.0, 44.5, 49.5);
    }

    void UpdateProjection()
    {
        const Config::Settings& settings = Config::g_Settings;

        // The box's edges curve once projected, so walk along all four of them.
        double minX = 1e18, maxX = -1e18, minY = 1e18, maxY = -1e18;
        for (int i = 0; i <= 24; ++i)
        {
            const double f = i / 24.0;
            const double lat = settings.MapMinLat + (settings.MapMaxLat - settings.MapMinLat) * f;
            const double lon = settings.MapMinLon + (settings.MapMaxLon - settings.MapMinLon) * f;
            const double edge[4][2] = {{lat, settings.MapMinLon}, {lat, settings.MapMaxLon}, {settings.MapMinLat, lon}, {settings.MapMaxLat, lon}};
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

        // Room for the notifications along the top and the legend along the bottom.
        const D2D1_RECT_F inner = Core::Deflate(Style::Layout.Map, 40, 60, 40, 72);
        s_Scale = std::min((inner.right - inner.left) / (maxX - minX), (inner.bottom - inner.top) / (maxY - minY));
        s_CenterX = (minX + maxX) / 2;
        s_CenterY = (minY + maxY) / 2;
        s_ScreenX = (inner.left + inner.right) / 2;
        s_ScreenY = (inner.top + inner.bottom) / 2;
    }

    D2D1_POINT_2F Project(double lat, double lon)
    {
        double x, y;
        s_Projection.Project(lat, lon, x, y);
        return {s_ScreenX + static_cast<float>((x - s_CenterX) * s_Scale), s_ScreenY - static_cast<float>((y - s_CenterY) * s_Scale)};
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
