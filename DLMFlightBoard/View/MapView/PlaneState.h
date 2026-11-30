#pragma once
#include "Functions/FlightFeatures/FlightTypes.h"

namespace View::Map
{
    // An aircraft on the map remembers itself between frames: it glides between position fixes,
    // turns smoothly, fades in and out, and its label slides when it has to move.
    struct PlaneState
    {
        Features::Flights::MapPlane Plane;
        D2D1_POINT_2F At{};
        float Angle = 0.f;
        float Alpha = 0.f;
        bool Alive = false;
        bool Init = false;
        D2D1_COLOR_F Color{};

        // label
        D2D1_RECT_F Label{};
        int LabelSpot = -1;
        float LabelAlpha = 0.f;
        bool LabelInit = false;

        // A new fix makes the aircraft jump; the jump is kept as an offset and eased out.
        double OffsetLat = 0, OffsetLon = 0;
        double LastTargetLat = 0, LastTargetLon = 0;
        double LastFixTime = 0;
        bool SmoothInit = false;
    };

    // Labels go on last, so they sit above every aircraft.
    void PlaneLabelsView(const std::vector<PlaneState*>& planes);
}
