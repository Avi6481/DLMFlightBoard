#pragma once
#include "Functions/RoadFeatures/Conditions/RoadTypes.h"
#include "UI/Core/Text.h"
#include "UI/Widgets/Animation/Animation.h"
#include "UI/Widgets/Icon/IconShapes.h"

// The band under the map and the board: Ontario 511 for the drives home.
//   ROADS HOME ──────────────────────────────────────── ONTARIO 511 · 14:40
//   [ camera ]  [ Cochrane – Timmins ] [ Timmins – Sudbury ] │ [ ... ] [ ... ] [ ... ]
namespace View::Roads
{
    struct ScrollingText
    {
        UI::Animation::TypewriterTransition Writer;
        std::wstring Text;
        uint32_t LayoutRevision = 0;
        float Width = 0.f;
        double Elapsed = 0;
    };

    void View();
    void ReleaseCameras(); // the graphics device was lost: decoded pictures go with it

    // One highway camera at a time, stretch by stretch. Returns the stretch on camera (-1: none).
    int CameraView(D2D1_RECT_F frame);
    bool DrawCameraSnapshot(const Features::Roads::RoadCamera& camera, const D2D1_RECT_F& frame);

    // What's written on one stretch's card. `onCamera` is how strongly it is marked as the one on
    // camera (0 = it isn't).
    void RoadCardView(const Features::Roads::RoadStatus& road, size_t index, float left, float top, float width, float bottom, float onCamera);

    D2D1_COLOR_F RoadAccent(const Features::Roads::RoadStatus& road); // the card's colour: its condition, or yellow for a collision

    // Pieces of a road card, also used by the quiet screen's shorter rows.
    bool DrawRoadText(ScrollingText& scroll, UI::Font font, D2D1_RECT_F clip, float baseline, D2D1_COLOR_F color,
                      UI::Align align = UI::Align::Left, float spacing = 0.f);
    float DrawShields(const Features::Roads::RoadStatus& road, float left, float right, float top, float onCamera); // returns where the shields end
    D2D1_RECT_F DrawConditionStrip(const Features::Roads::RoadStatus& road, float left, float right, float y, bool labelWorstSection = true);
    void DrawTowns(const Features::Roads::RoadStatus& road, float left, float right, float y, const D2D1_RECT_F& named);
    UI::Icons::Icon ConditionIcon(const Features::Roads::RoadStatus& road);
}
