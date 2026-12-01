#include "Common.hpp"
#include "MapView.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "UI/Core/Draw.h"
#include "UI/Map/MapPaths.h"
#include "UI/Map/MapStyle.h"
#include "UI/Map/Projection.h"
#include "UI/Style/Layout.h"
#include "UI/Widgets/Animation/Animation.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Map
{
    // One flight's path: the geometry is rebuilt only when the track gains a point or the map moves.
    struct TrackState
    {
        ComPtr<ID2D1PathGeometry> Seen; // where ADS-B saw it
        ComPtr<ID2D1PathGeometry> Gap;  // the stretches below radar coverage, to and from the airport
        size_t Signature = 0;
        int Revision = -1;
        float Alpha = 0.f;
        bool Alive = false;
        bool Init = false;
    };

    static std::unordered_map<std::string, TrackState> s_Tracks;

    void ResetDayTracks()
    {
        s_Tracks.clear();
    }

    static void BuildGeometry(const DayTrack& track, TrackState& state)
    {
        // Points closer together than a pixel or so add nothing.
        std::vector<D2D1_POINT_2F> points;
        for (const Geo::LL& at : track.Pts)
        {
            const D2D1_POINT_2F p = UI::Map::Project(at);
            if (!points.empty() && std::fabs(p.x - points.back().x) + std::fabs(p.y - points.back().y) < 1.5f)
                continue;
            points.push_back(p);
        }
        if (points.size() == 1 && track.Pts.size() > 1)
            points.push_back(UI::Map::Project(track.Pts.back()));

        state.Seen = UI::Map::Polyline(points);
        state.Gap.Reset();
        if ((!track.HasStart && !track.HasEnd) || points.empty() || FAILED(Core::Factory()->CreatePathGeometry(&state.Gap)))
            return;

        ComPtr<ID2D1GeometrySink> sink;
        state.Gap->Open(&sink);
        if (track.HasStart)
        {
            sink->BeginFigure(UI::Map::Project(track.Start), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(points.front());
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
        }
        if (track.HasEnd)
        {
            sink->BeginFigure(points.back(), D2D1_FIGURE_BEGIN_HOLLOW);
            sink->AddLine(UI::Map::Project(track.End));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
        }
        sink->Close();
    }

    // True when there is anything to draw.
    static bool Update()
    {
        for (auto& [key, state] : s_Tracks)
            state.Alive = false;

        for (const DayTrack& track : BoardData::Current().Tracks)
        {
            TrackState& state = s_Tracks[track.Key];
            const size_t signature = track.Pts.size() * 4 + (track.HasStart ? 1 : 0) + (track.HasEnd ? 2 : 0);
            if (state.Signature != signature || state.Revision != UI::Map::ProjectionRevision())
            {
                state.Signature = signature;
                state.Revision = UI::Map::ProjectionRevision();
                BuildGeometry(track, state);
            }
            if (!state.Init)
            {
                state.Init = true;
                state.Alpha = Primed() ? 0.f : 1.f; // later tracks fade in
            }
            state.Alive = true;
        }

        bool any = false;
        for (auto it = s_Tracks.begin(); it != s_Tracks.end();)
        {
            TrackState& state = it->second;
            state.Alpha = Animation::Ease(state.Alpha, state.Alive ? 1.f : 0.f, Animation::g_AnimationStyle.PlaneFade);
            if (!state.Alive && state.Alpha < 0.01f)
            {
                it = s_Tracks.erase(it);
                continue;
            }
            any = true;
            ++it;
        }
        return any;
    }

    // Every flight in or out of the mine today, as one faint layer under the aircraft. Drawn into a
    // layer at full strength and composited once, so the busy Timmins corridor doesn't add up to a
    // bright line where the day's tracks overlap.
    void DayTracksView()
    {
        const UI::Map::MapStyle& S = UI::Map::g_MapStyle;

        if (!Update() || S.TrackAlpha <= 0.003f)
            return;

        Core::Context()->PushLayer(
            D2D1::LayerParameters1(Style::Layout.Map, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), S.TrackAlpha), nullptr);

        for (const auto& [key, state] : s_Tracks)
        {
            const D2D1_COLOR_F color = Core::Color(S.Track, state.Alpha);
            Core::Path(state.Gap.Get(), Core::Fade(color, S.TrackGapShare), S.TrackWidth, Core::g_Strokes.Dot.Get());
            Core::Path(state.Seen.Get(), color, S.TrackWidth, Core::g_Strokes.Round.Get());
        }

        Core::Context()->PopLayer();
    }
}
