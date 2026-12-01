#pragma once

namespace Features::Flights
{
    struct TrailPoint
    {
        double Lat, Lon, T, Alt;
    };

    // One aircraft as reported by an ADS-B source (readsb / ADSBx v2 JSON format).
    struct Aircraft
    {
        std::string Hex;      // ICAO 24-bit address, lower case
        std::string Callsign; // trimmed, upper case, e.g. "PAG734"
        std::string Reg;      // e.g. "C-GJVW"
        std::string Type;     // ICAO type, e.g. "DH8C"
        double Lat = 0, Lon = 0, AltFt = 0, Gs = 0, Track = 0, VsFpm = 0;
        bool HasPos = false, HasAlt = false, HasTrack = false, HasGs = false, OnGround = false;
        double PosTime = 0;  // epoch of the last position fix
        double LastSeen = 0; // epoch of the last message of any kind
        std::wstring Source; // where the last position came from, e.g. ADSB.FI or FLIGHTAWARE
        std::vector<TrailPoint> Trail;

        Geo::LL Ll() const
        {
            return {Lat, Lon};
        }
        bool Airborne() const
        {
            return !OnGround;
        }
    };

    struct FeedHealth
    {
        double LastOk = 0;   // epoch of last good update (0 = never)
        std::wstring Source; // name of the feed that last succeeded
        std::wstring Error;  // last error (cleared on success)
        int Count = 0;       // aircraft in last response
        bool Demo = false;
    };

    // Dead-reckons the last fix forward along its track (capped at maxSec).
    Geo::LL PredictPosition(const Aircraft& a, double now, double maxSec = 90);

    std::string NormalizeReg(const std::string& r); // "C-GJVW" -> "CGJVW"
}
