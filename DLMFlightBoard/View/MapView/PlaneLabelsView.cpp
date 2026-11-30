#include "Common.hpp"
#include "MapView.h"
#include "PlaneState.h"

#include "UI/Core/Draw.h"
#include "UI/Core/Text.h"
#include "UI/Map/Basemap.h"
#include "UI/Style/Layout.h"
#include "UI/Style/Style.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Card/Card.h"

using namespace UI;

namespace View::Map
{
    static constexpr int SpotCount = 8; // four corners close to the aircraft, then four further out
    static constexpr float LabelHeight = 68.f;
    static constexpr float Blocked = 1e30f;

    // Everything a label must keep clear of: names on the map, the legend, the aurora card and
    // the aircraft themselves.
    static std::vector<D2D1_RECT_F> Obstacles(const std::vector<PlaneState*>& planes)
    {
        std::vector<D2D1_RECT_F> taken = UI::Map::AirportLabelRects();
        taken.insert(taken.end(), UI::Map::PlaceLabelRects().begin(), UI::Map::PlaceLabelRects().end());
        taken.push_back(UI::Map::LegendRect());

        const D2D1_RECT_F aurora = AuroraCardRect();
        if (aurora.right > aurora.left)
            taken.push_back(aurora);

        for (const PlaneState* plane : planes)
            taken.push_back({plane->At.x - 14, plane->At.y - 14, plane->At.x + 14, plane->At.y + 14});

        return taken;
    }

    // The spot that covers the least of what is already there. A label doesn't hop between
    // near-equal spots: it stays where it is unless another one is clearly better.
    static D2D1_RECT_F ChooseSpot(PlaneState& state, float width, const std::vector<D2D1_RECT_F>& taken)
    {
        const D2D1_RECT_F area = Core::Deflate(Style::Layout.Map, 8);
        const D2D1_POINT_2F at = state.At;

        D2D1_RECT_F spots[SpotCount];
        float score[SpotCount];
        for (int i = 0; i < SpotCount; ++i)
        {
            const float offsetX = i < 4 ? 22.f : 52.f;
            const float offsetY = i < 4 ? 10.f : 42.f;
            const bool right = (i % 4) < 2;
            const bool up = (i % 2) == 0;
            const float x = right ? at.x + offsetX : at.x - offsetX - width;
            const float y = up ? at.y - offsetY - LabelHeight : at.y + offsetY + 2;

            spots[i] = {x, y, x + width, y + LabelHeight};
            score[i] = Blocked;
            if (!Core::Inside(area, spots[i]))
                continue;

            float overlap = 0.f;
            for (const D2D1_RECT_F& other : taken)
            {
                if (std::fabs((other.left + other.right) / 2 - at.x) < 0.5f && std::fabs((other.top + other.bottom) / 2 - at.y) < 0.5f)
                    continue; // this aircraft's own icon

                const float overlapX = std::min(spots[i].right + 4, other.right) - std::max(spots[i].left - 4, other.left);
                const float overlapY = std::min(spots[i].bottom + 4, other.bottom) - std::max(spots[i].top - 4, other.top);
                if (overlapX > 0 && overlapY > 0)
                    overlap += overlapX * overlapY;
            }
            score[i] = overlap + i * 40.f;
        }

        int best = 0;
        for (int i = 1; i < SpotCount; ++i)
            if (score[i] < score[best])
                best = i;

        if (state.LabelSpot >= 0 && score[state.LabelSpot] < 1e29f && score[state.LabelSpot] <= score[best] * 1.25f + 300.f)
            best = state.LabelSpot;

        state.LabelSpot = best;
        return spots[best];
    }

    // ┃ PAG 4120
    // ┃ 15,000 FT · 231 KT
    // ┃ ETA 15:01 · 22 MIN
    static void DrawLabel(const PlaneState& state, float alpha)
    {
        const Style::StyleConfig& S = Style::Style;
        const Features::Flights::MapPlane& plane = state.Plane;
        const D2D1_RECT_F& label = state.Label;
        const D2D1_POINT_2F at = state.At;

        // a thin line from the aircraft to the label's nearest corner
        const D2D1_POINT_2F corner{label.left > at.x ? label.left : label.right, label.bottom < at.y ? label.bottom : label.top};
        const float dx = corner.x - at.x, dy = corner.y - at.y;
        const float length = std::sqrt(dx * dx + dy * dy);
        if (length > 16)
            Core::Line({at.x + dx / length * 15, at.y + dy / length * 15}, corner, Core::Fade(state.Color, 0.55f * alpha), 1.0f);

        Widgets::Card(label, Core::Color(S.Header, 0.9f), state.Color, alpha);
        Core::Text(Font::Plane, plane.Label, label.left + 14, label.top + 23, Core::Color(S.Text, alpha));
        Core::Text(Font::PlaneSmall, plane.Line2, label.left + 14, label.top + 42, Core::Color(S.TextSoft, alpha));
        Core::Text(Font::Delta, plane.Line3, label.left + 14, label.top + 59, Core::Fade(state.Color, alpha));
    }

    void PlaneLabelsView(const std::vector<PlaneState*>& planes)
    {
        const Animation::AnimationStyle& motion = Animation::g_AnimationStyle;
        std::vector<D2D1_RECT_F> taken = Obstacles(planes);

        for (PlaneState* plane : planes)
        {
            PlaneState& state = *plane;
            const float width = std::max({Core::TextWidth(Font::Plane, state.Plane.Label), Core::TextWidth(Font::PlaneSmall, state.Plane.Line2),
                                          Core::TextWidth(Font::Delta, state.Plane.Line3)}) +
                                26;

            const D2D1_RECT_F spot = ChooseSpot(state, width, taken);
            if (!state.LabelInit)
            {
                state.Label = spot;
                state.LabelInit = true;
                state.LabelAlpha = state.Alpha;
            }
            else
            {
                state.Label.left = Animation::Ease(state.Label.left, spot.left, motion.LabelGlide);
                state.Label.top = Animation::Ease(state.Label.top, spot.top, motion.LabelGlide);
            }
            state.Label.right = state.Label.left + width;
            state.Label.bottom = state.Label.top + LabelHeight;
            state.LabelAlpha = Animation::Ease(state.LabelAlpha, 1.f, motion.PlaneFade);

            taken.push_back(state.Label);
            DrawLabel(state, state.LabelAlpha * state.Alpha);
        }
    }
}
