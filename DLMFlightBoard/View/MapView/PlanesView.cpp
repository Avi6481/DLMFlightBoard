#include "Common.hpp"
#include "MapView.h"
#include "PlaneState.h"

#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/FlightFeatures/Tracker/FlightText.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "UI/Core/Draw.h"
#include "UI/Core/Status.h"
#include "UI/Core/Text.h"
#include "UI/Map/MapPaths.h"
#include "UI/Map/Projection.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Style/Tones.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Plane/Plane.h"

using namespace UI;
using namespace Features::Flights;

namespace View::Map
{
    static constexpr double TrailSeconds = 1500; // how much of the path behind a flight is drawn
    static constexpr size_t MaxOverheadNames = 6;

    // The dashed line from a flight to where it is going, rebuilt every couple of seconds (and
    // every frame while the map glides).
    struct RouteLine
    {
        ComPtr<ID2D1PathGeometry> Path;
        double Built = 0;
        int Revision = -1;
    };

    static std::unordered_map<std::string, PlaneState> s_Planes;
    static std::unordered_map<std::string, RouteLine> s_Routes;

    void ResetPlanes()
    {
        s_Planes.clear();
        s_Routes.clear();
    }

    static std::unordered_map<std::string, const Aircraft*> LiveByHex()
    {
        std::unordered_map<std::string, const Aircraft*> byHex;
        for (const Aircraft& aircraft : Traffic::Live)
            byHex[aircraft.Hex] = &aircraft;

        return byHex;
    }

    // A new fix would make the aircraft jump: absorb the jump and ease it out instead.
    static Geo::LL Smooth(PlaneState& state, Geo::LL position, const Aircraft& aircraft)
    {
        if (!state.SmoothInit)
        {
            state.SmoothInit = true;
            state.LastFixTime = aircraft.PosTime;
        }
        else if (aircraft.PosTime != state.LastFixTime)
        {
            state.OffsetLat = state.LastTargetLat + state.OffsetLat - position.Lat;
            state.OffsetLon = state.LastTargetLon + state.OffsetLon - position.Lon;
            if (std::fabs(state.OffsetLat) > 0.08 || std::fabs(state.OffsetLon) > 0.12)
                state.OffsetLat = state.OffsetLon = 0; // too far to glide: just move
            state.LastFixTime = aircraft.PosTime;
        }

        const double keep = std::exp(-Core::g_Status.DeltaTime / 1.2);
        state.OffsetLat *= keep;
        state.OffsetLon *= keep;
        state.LastTargetLat = position.Lat;
        state.LastTargetLon = position.Lon;

        position.Lat += state.OffsetLat;
        position.Lon += state.OffsetLon;
        return position;
    }

    static void Update(const std::unordered_map<std::string, const Aircraft*>& byHex)
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        const float dt = Core::g_Status.DeltaTime;

        for (auto& [key, state] : s_Planes)
            state.Alive = false;

        for (const MapPlane& plane : BoardData::Current().Planes)
        {
            PlaneState& state = s_Planes[!plane.Key.empty() ? plane.Key : "hex|" + plane.Hex];

            Geo::LL position = plane.Pos;
            const auto live = plane.Hex.empty() ? byHex.end() : byHex.find(plane.Hex);
            if (live != byHex.end())
                position = Smooth(state, position, *live->second);

            const float angle = UI::Map::ScreenAngle(position, plane.Track);
            const D2D1_COLOR_F color = plane.Tracked ? Style::ToneColor(plane.Tone) : Core::Color(Style::Style.TextDisabled, 0.9f);
            if (!state.Init)
            {
                state.Init = true;
                state.Alpha = Primed() ? 0.f : 1.f; // later arrivals fade in
                state.Angle = angle;
                state.Color = color;
            }
            else
            {
                state.Angle += static_cast<float>(Geo::AngleDiff(angle, state.Angle)) * (1.f - std::exp(-dt / 0.6f));
                state.Color = Animation::EaseColor(state.Color, color, motion.ToneFade);
            }

            state.Plane = plane;
            state.Plane.Pos = position;
            state.At = UI::Map::Project(position);
            state.Alive = true;
        }

        for (auto it = s_Planes.begin(); it != s_Planes.end();)
        {
            PlaneState& state = it->second;
            state.Alpha = Animation::Ease(state.Alpha, state.Alive ? 1.f : 0.f, motion.PlaneFade);
            if (!state.Alive && state.Alpha < 0.01f)
                it = s_Planes.erase(it);
            else
                ++it;
        }
    }

    // Other traffic: a small grey aircraft, named only when it's one of the airliners listed as overhead.
    static void DrawOtherTraffic(const PlaneState& state)
    {
        const MapPlane& plane = state.Plane;
        const std::vector<OverheadItem>& overhead = BoardData::Current().Overhead;

        Widgets::Plane(state.At, state.Angle, plane.OnGround ? 0.5f : 0.62f, state.Color, true, false, state.Alpha);

        for (size_t i = 0; i < overhead.size() && i < MaxOverheadNames; ++i)
        {
            if (overhead[i].Hex != plane.Hex)
                continue;

            Core::Text(Font::Foot, FormatIdent(overhead[i].Callsign), state.At.x + 11, state.At.y + 4, Core::Color(Style::Style.TextDisabled, state.Alpha), Align::Left, 0.f, 1.f);
            break;
        }
    }

    static void DrawRoute(const std::string& key, const PlaneState& state)
    {
        const MapPlane& plane = state.Plane;
        const double now = Core::g_Status.Now;

        RouteLine& route = s_Routes[key];
        if (!route.Path || now - route.Built > 2.0 || now < route.Built || route.Revision != UI::Map::ProjectionRevision())
        {
            route.Path = UI::Map::GreatCirclePath(plane.Pos, plane.Dest, 24);
            route.Built = now;
            route.Revision = UI::Map::ProjectionRevision();
        }
        Core::Path(route.Path.Get(), Core::Fade(state.Color, 0.5f * state.Alpha), 1.6f, Core::g_Strokes.Dash.Get());
    }

    // Where it has been in the last 25 minutes, fading with age.
    static void DrawTrail(const PlaneState& state, const Aircraft& aircraft)
    {
        const double now = Core::g_Status.Now;
        ID2D1StrokeStyle* round = Core::g_Strokes.Round.Get();

        D2D1_POINT_2F previous{};
        bool havePrevious = false;
        for (const TrailPoint& point : aircraft.Trail)
        {
            const double age = now - point.T;
            if (age > TrailSeconds)
                continue;

            const D2D1_POINT_2F p = UI::Map::Project(point.Lat, point.Lon);
            if (havePrevious)
            {
                const float dx = p.x - previous.x, dy = p.y - previous.y;
                if (dx * dx + dy * dy < 9.f)
                    continue; // ~3 px minimum segment

                const float alpha = 0.06f + 0.6f * static_cast<float>(1.0 - age / TrailSeconds);
                Core::Line(previous, p, Core::Fade(state.Color, alpha * state.Alpha), 2.2f, round);
            }
            previous = p;
            havePrevious = true;
        }

        if (havePrevious)
            Core::Line(previous, state.At, Core::Fade(state.Color, 0.66f * state.Alpha), 2.2f, round);
    }

    void PlanesView()
    {
        const double now = Core::g_Status.Now;
        const D2D1_RECT_F visible = Core::Deflate(Style::Layout.Map, -40);
        const std::unordered_map<std::string, const Aircraft*> byHex = LiveByHex();

        Update(byHex);

        // Other traffic first, then the mine's own flights on top.
        std::vector<PlaneState*> labelled;
        for (int pass = 0; pass < 2; ++pass)
        {
            for (auto& [key, state] : s_Planes)
            {
                const MapPlane& plane = state.Plane;
                if (plane.Tracked != (pass == 1))
                    continue;

                if (state.At.x < visible.left || state.At.x > visible.right || state.At.y < visible.top || state.At.y > visible.bottom)
                    continue;

                if (!plane.Tracked)
                {
                    DrawOtherTraffic(state);
                    continue;
                }

                if (plane.HasDest && state.Alive)
                    DrawRoute(key, state);

                const auto live = (plane.Hex.empty() || !state.Alive) ? byHex.end() : byHex.find(plane.Hex);
                if (live != byHex.end() && !live->second->Trail.empty())
                    DrawTrail(state, *live->second);

                Widgets::Plane(state.At, state.Angle, 1.0f, state.Color, true, plane.Estimated, state.Alpha);
                labelled.push_back(&state);
            }
        }

        PlaneLabelsView(labelled);

        for (auto it = s_Routes.begin(); it != s_Routes.end();)
        {
            if (now - it->second.Built > 30)
                it = s_Routes.erase(it);
            else
                ++it;
        }
    }
}
