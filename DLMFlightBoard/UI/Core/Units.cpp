#include "Common.hpp"
#include "Units.h"

namespace UI::Units
{
    static constexpr double KilometresPerNauticalMile = 1.852;

    int KmFromNm(double nm)
    {
        return static_cast<int>(std::lround(nm * KilometresPerNauticalMile));
    }

    int KmhFromKnots(double knots)
    {
        return static_cast<int>(std::lround(knots * KilometresPerNauticalMile));
    }
}
