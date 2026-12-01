#pragma once

// Latitude / longitude to a place on the screen (Lambert conformal conic, fitted so an area of the
// map fills the map's region). The area is the box in settings.json "map", grown while a flight
// goes further; the map glides between the two.
namespace UI::Map
{
    struct MapArea
    {
        double MinLat = 0, MaxLat = 0, MinLon = 0, MaxLon = 0;

        bool operator==(const MapArea&) const = default;
    };

    // How the projected map sits on the screen: its scale and the projected point at the centre.
    struct MapFit
    {
        double Scale = 1, CenterX = 0, CenterY = 0;
    };

    void InitializeProjection();
    void UpdateProjection();              // after the screen is laid out again: snaps to the area
    bool SetMapArea(const MapArea& area); // true when it changed; the map then glides there
    void StepProjection();                // once a frame
    bool Gliding();                       // still on the way to the area
    int ProjectionRevision();             // goes up whenever Project() would give new answers
    const MapArea& TargetArea();
    MapFit TargetFit();

    // Project() uses this fit until it is put back; returns the one it replaced.
    MapFit UseFit(const MapFit& fit);
    // Moves what was drawn for one fit to where it sits on screen now.
    D2D1::Matrix3x2F FitToScreen(const MapFit& drawnWith);

    D2D1_POINT_2F Project(double lat, double lon);
    D2D1_POINT_2F Project(Geo::LL at);
    float ScreenAngle(Geo::LL at, double bearingDeg); // which way a compass bearing points on screen, in degrees
}
