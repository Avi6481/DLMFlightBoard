#pragma once
#include "Functions/RoadFeatures/Conditions/RoadTypes.h"

// The words on a road card, worked out from what 511 reports for the stretch.
namespace Features::Roads::Summary
{
    struct Headline
    {
        std::wstring Head;  // "Bare and wet", or the incident: "Collision"
        std::wstring Note1; // where it is
        std::wstring Note2; // "Drifting snow", or the road surface under an incident
    };

    bool HasIncident(const RoadStatus& road); // a collision or incident on a road that is still open
    Headline HeadlineOf(const RoadStatus& road, bool worstSectionNamed);
    std::wstring Place(std::wstring where);      // "From Gogama to Timmins" -> "Gogama – Timmins"
    std::wstring Length(const RoadStatus& road); // "≈ 270 km"; empty for a very short stretch
}
