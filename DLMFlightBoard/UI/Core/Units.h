#pragma once

// Passengers' units: km and km/h. Flying data comes in nautical miles and knots.
namespace UI::Units
{
    int KmFromNm(double nm);
    int KmhFromKnots(double knots);
}
