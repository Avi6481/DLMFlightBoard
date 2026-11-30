#pragma once

// Latitude / longitude to a place on the screen (Lambert conformal conic, fitted so the box in
// settings.json "map" fills the map's region).
namespace UI::Map
{
    void InitializeProjection();
    void UpdateProjection(); // after the screen is laid out again

    D2D1_POINT_2F Project(double lat, double lon);
    D2D1_POINT_2F Project(Geo::LL at);
    float ScreenAngle(Geo::LL at, double bearingDeg); // which way a compass bearing points on screen, in degrees
}
