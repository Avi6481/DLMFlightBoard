#pragma once
#include <cmath>

namespace Geo
{
    constexpr double Pi = 3.14159265358979323846;
    constexpr double Deg = Pi / 180.0;
    constexpr double EarthRadiusNm = 3440.065;
    constexpr double EarthRadiusKm = 6371.0;

    struct LL
    {
        double Lat = 0, Lon = 0;
    };

    inline double DistNm(LL a, LL b)
    {
        double p1 = a.Lat * Deg, p2 = b.Lat * Deg;
        double dp = p2 - p1, dl = (b.Lon - a.Lon) * Deg;
        double h = std::sin(dp / 2) * std::sin(dp / 2) + std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
        return 2 * EarthRadiusNm * std::asin(std::sqrt(h < 1 ? h : 1));
    }

    inline double NormDeg(double d)
    {
        d = std::fmod(d, 360.0);
        return d < 0 ? d + 360.0 : d;
    }

    // Signed difference a-b wrapped to [-180, 180).
    inline double AngleDiff(double a, double b)
    {
        double d = std::fmod(a - b + 540.0, 360.0);
        if (d < 0)
            d += 360.0;
        return d - 180.0;
    }

    inline double BearingDeg(LL a, LL b)
    {
        double p1 = a.Lat * Deg, p2 = b.Lat * Deg, dl = (b.Lon - a.Lon) * Deg;
        double y = std::sin(dl) * std::cos(p2);
        double x = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
        return NormDeg(std::atan2(y, x) / Deg);
    }

    inline LL Destination(LL a, double bearingDeg, double distNm)
    {
        double d = distNm / EarthRadiusNm, th = bearingDeg * Deg;
        double p1 = a.Lat * Deg, l1 = a.Lon * Deg;
        double p2 = std::asin(std::sin(p1) * std::cos(d) + std::cos(p1) * std::sin(d) * std::cos(th));
        double l2 = l1 + std::atan2(std::sin(th) * std::sin(d) * std::cos(p1), std::cos(d) - std::sin(p1) * std::sin(p2));
        return {p2 / Deg, l2 / Deg};
    }

    // Point a fraction f of the way along the great circle from a to b.
    inline LL Intermediate(LL a, LL b, double f)
    {
        double p1 = a.Lat * Deg, l1 = a.Lon * Deg, p2 = b.Lat * Deg, l2 = b.Lon * Deg;
        double d = DistNm(a, b) / EarthRadiusNm;
        if (d < 1e-9)
            return a;
        double weightA = std::sin((1 - f) * d) / std::sin(d), weightB = std::sin(f * d) / std::sin(d);
        double x = weightA * std::cos(p1) * std::cos(l1) + weightB * std::cos(p2) * std::cos(l2);
        double y = weightA * std::cos(p1) * std::sin(l1) + weightB * std::cos(p2) * std::sin(l2);
        double z = weightA * std::sin(p1) + weightB * std::sin(p2);
        return {std::atan2(z, std::sqrt(x * x + y * y)) / Deg, std::atan2(y, x) / Deg};
    }

    // Distance of p from the great circle through a->b (nm, unsigned).
    inline double CrossTrackNm(LL a, LL b, LL p)
    {
        double d13 = DistNm(a, p) / EarthRadiusNm;
        double t13 = BearingDeg(a, p) * Deg, t12 = BearingDeg(a, b) * Deg;
        return std::fabs(std::asin(std::sin(d13) * std::sin(t13 - t12)) * EarthRadiusNm);
    }

    // Spherical Lambert Conformal Conic. Output in km, +x east, +y north.
    struct LCC
    {
        double N = 0, F = 0, Rho0 = 0, Lon0 = 0;

        void Init(double lat0, double lon0deg, double lat1, double lat2)
        {
            double p0 = lat0 * Deg, p1 = lat1 * Deg, p2 = lat2 * Deg;
            N = std::log(std::cos(p1) / std::cos(p2)) / std::log(std::tan(Pi / 4 + p2 / 2) / std::tan(Pi / 4 + p1 / 2));
            F = std::cos(p1) * std::pow(std::tan(Pi / 4 + p1 / 2), N) / N;
            Rho0 = EarthRadiusKm * F / std::pow(std::tan(Pi / 4 + p0 / 2), N);
            Lon0 = lon0deg;
        }

        void Project(double lat, double lon, double& x, double& y) const
        {
            double rho = EarthRadiusKm * F / std::pow(std::tan(Pi / 4 + lat * Deg / 2), N);
            double th = N * (lon - Lon0) * Deg;
            x = rho * std::sin(th);
            y = Rho0 - rho * std::cos(th);
        }
    };

    // Sun elevation in degrees above the horizon (low-precision solar formula, ~0.1 deg; plenty
    // for day/night icons and "is it dark enough for the northern lights").
    inline double SunElevationDeg(LL at, double epochUtc)
    {
        double d = epochUtc / 86400.0 + 2440587.5 - 2451545.0; // days since J2000.0
        double g = NormDeg(357.529 + 0.98560028 * d) * Deg;
        double q = NormDeg(280.459 + 0.98564736 * d);
        double l = NormDeg(q + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g)) * Deg;
        double e = (23.439 - 0.00000036 * d) * Deg;
        double ra = std::atan2(std::cos(e) * std::sin(l), std::cos(l));
        double dec = std::asin(std::sin(e) * std::sin(l));
        double gmst = NormDeg((18.697374558 + 24.06570982441908 * d) * 15.0);
        double ha = (gmst + at.Lon) * Deg - ra;
        double lat = at.Lat * Deg;
        return std::asin(std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(ha)) / Deg;
    }
} // namespace Geo
