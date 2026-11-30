#include "Common.hpp"
#include "Aircraft.h"

namespace Features::Flights
{
    Geo::LL PredictPosition(const Aircraft& a, double now, double maxSec)
    {
        if (!a.HasPos)
            return {a.Lat, a.Lon};
        if (a.OnGround || !a.HasTrack || !a.HasGs || a.Gs < 40)
            return {a.Lat, a.Lon};
        double dt = std::clamp(now - a.PosTime, 0.0, maxSec);
        return Geo::Destination({a.Lat, a.Lon}, a.Track, a.Gs * dt / 3600.0);
    }

    std::string NormalizeReg(const std::string& r)
    {
        std::string out;
        for (char c : r)
            if (c != '-' && c != ' ')
                out += (char)toupper((unsigned char)c);
        return out;
    }
}
