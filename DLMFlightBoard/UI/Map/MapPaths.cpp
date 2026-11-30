#include "Common.hpp"
#include "MapPaths.h"
#include "Projection.h"

#include "UI/Core/Draw.h"
#include "UI/Style/Layout.h"

namespace UI::Map
{
    ComPtr<ID2D1PathGeometry> Polyline(const std::vector<D2D1_POINT_2F>& points)
    {
        ComPtr<ID2D1PathGeometry> path;
        if (points.size() < 2 || FAILED(Core::Factory()->CreatePathGeometry(&path)))
            return nullptr;

        ComPtr<ID2D1GeometrySink> sink;
        path->Open(&sink);
        sink->BeginFigure(points[0], D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size()) - 1);
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        return path;
    }

    ComPtr<ID2D1PathGeometry> GreatCirclePath(Geo::LL from, Geo::LL to, int segments)
    {
        ComPtr<ID2D1PathGeometry> path;
        if (FAILED(Core::Factory()->CreatePathGeometry(&path)))
            return nullptr;

        ComPtr<ID2D1GeometrySink> sink;
        path->Open(&sink);
        sink->BeginFigure(Project(from), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i <= segments; ++i)
            sink->AddLine(Project(Geo::Intermediate(from, to, static_cast<double>(i) / segments)));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        return path;
    }

    ComPtr<ID2D1PathGeometry> CirclePath(Geo::LL center, double radiusNm)
    {
        ComPtr<ID2D1PathGeometry> path;
        if (FAILED(Core::Factory()->CreatePathGeometry(&path)))
            return nullptr;

        ComPtr<ID2D1GeometrySink> sink;
        path->Open(&sink);
        sink->BeginFigure(Project(Geo::Destination(center, 0, radiusNm)), D2D1_FIGURE_BEGIN_HOLLOW);
        for (int i = 1; i < 144; ++i)
            sink->AddLine(Project(Geo::Destination(center, i * 2.5, radiusNm)));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        return path;
    }

    ComPtr<ID2D1PathGeometry> LayerPath(const Features::Map::MapLayer* layer, bool closed, int minClass, int maxClass)
    {
        if (!layer)
            return nullptr;

        ComPtr<ID2D1PathGeometry> path;
        if (FAILED(Core::Factory()->CreatePathGeometry(&path)))
            return nullptr;

        ComPtr<ID2D1GeometrySink> sink;
        path->Open(&sink);
        sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);

        const D2D1_RECT_F visible = Core::Deflate(Style::Layout.Map, -80);
        std::vector<D2D1_POINT_2F> points;
        for (const auto& feature : layer->Features)
        {
            if (feature.Klass < minClass || feature.Klass > maxClass)
                continue;

            for (const auto& part : feature.Parts)
            {
                if (part.size() < (closed ? 3u : 2u))
                    continue;

                points.clear();
                D2D1_RECT_F bounds{1e9f, 1e9f, -1e9f, -1e9f};
                for (const auto& mapPoint : part)
                {
                    const D2D1_POINT_2F p = Project(mapPoint.Lat, mapPoint.Lon);
                    points.push_back(p);
                    bounds.left = std::min(bounds.left, p.x);
                    bounds.top = std::min(bounds.top, p.y);
                    bounds.right = std::max(bounds.right, p.x);
                    bounds.bottom = std::max(bounds.bottom, p.y);
                }
                if (!Core::Overlaps(bounds, visible))
                    continue;

                sink->BeginFigure(points[0], closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
                sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size()) - 1);
                sink->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
            }
        }
        sink->Close();
        return path;
    }
}
