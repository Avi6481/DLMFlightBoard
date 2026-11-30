#pragma once
#include "Functions/RoadFeatures/Conditions/RoadTypes.h"

// The band under the map and the board: Ontario 511 for the drives home.
//   ROADS HOME ──────────────────────────────────────── ONTARIO 511 · 14:40
//   [ camera ]  [ Cochrane – Timmins ] [ Timmins – Sudbury ] │ [ ... ] [ ... ] [ ... ]
namespace View::Roads
{
    void View();
    void ReleaseCameras(); // the graphics device was lost: decoded pictures go with it

    // One highway camera at a time, stretch by stretch. Returns the stretch on camera (-1: none).
    int CameraView(D2D1_RECT_F frame);

    // What's written on one stretch's card. `onCamera` is how strongly it is marked as the one on
    // camera (0 = it isn't).
    void RoadCardView(const Features::Roads::RoadStatus& road, size_t index, float left, float top, float width, float bottom, float onCamera);

    D2D1_COLOR_F RoadAccent(const Features::Roads::RoadStatus& road); // the card's colour: its condition, or yellow for a collision
}
