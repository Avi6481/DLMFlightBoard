#pragma once
#include <cmath>

namespace Geo {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;
constexpr double kEarthNm = 3440.065;
constexpr double kEarthKm = 6371.0;

struct LL {
    double lat = 0, lon = 0;
};

inline double DistNm(LL a, LL b) {
    double p1 = a.lat * kDeg, p2 = b.lat * kDeg;
    double dp = p2 - p1, dl = (b.lon - a.lon) * kDeg;
    double h = std::sin(dp / 2) * std::sin(dp / 2) + std::cos(p1) * std::cos(p2) * std::sin(dl / 2) * std::sin(dl / 2);
    return 2 * kEarthNm * std::asin(std::sqrt(h < 1 ? h : 1));
}

inline double NormDeg(double d) {
    d = std::fmod(d, 360.0);
    return d < 0 ? d + 360.0 : d;
}

// Signed difference a-b wrapped to [-180, 180).
inline double AngleDiff(double a, double b) {
    double d = std::fmod(a - b + 540.0, 360.0);
    if (d < 0) d += 360.0;
    return d - 180.0;
}

inline double BearingDeg(LL a, LL b) {
    double p1 = a.lat * kDeg, p2 = b.lat * kDeg, dl = (b.lon - a.lon) * kDeg;
    double y = std::sin(dl) * std::cos(p2);
    double x = std::cos(p1) * std::sin(p2) - std::sin(p1) * std::cos(p2) * std::cos(dl);
    return NormDeg(std::atan2(y, x) / kDeg);
}

inline LL Destination(LL a, double bearingDeg, double distNm) {
    double d = distNm / kEarthNm, th = bearingDeg * kDeg;
    double p1 = a.lat * kDeg, l1 = a.lon * kDeg;
    double p2 = std::asin(std::sin(p1) * std::cos(d) + std::cos(p1) * std::sin(d) * std::cos(th));
    double l2 = l1 + std::atan2(std::sin(th) * std::sin(d) * std::cos(p1), std::cos(d) - std::sin(p1) * std::sin(p2));
    return {p2 / kDeg, l2 / kDeg};
}

// Point a fraction f of the way along the great circle from a to b.
inline LL Intermediate(LL a, LL b, double f) {
    double p1 = a.lat * kDeg, l1 = a.lon * kDeg, p2 = b.lat * kDeg, l2 = b.lon * kDeg;
    double d = DistNm(a, b) / kEarthNm;
    if (d < 1e-9) return a;
    double A = std::sin((1 - f) * d) / std::sin(d), B = std::sin(f * d) / std::sin(d);
    double x = A * std::cos(p1) * std::cos(l1) + B * std::cos(p2) * std::cos(l2);
    double y = A * std::cos(p1) * std::sin(l1) + B * std::cos(p2) * std::sin(l2);
    double z = A * std::sin(p1) + B * std::sin(p2);
    return {std::atan2(z, std::sqrt(x * x + y * y)) / kDeg, std::atan2(y, x) / kDeg};
}

// Distance of p from the great circle through a->b (nm, unsigned).
inline double CrossTrackNm(LL a, LL b, LL p) {
    double d13 = DistNm(a, p) / kEarthNm;
    double t13 = BearingDeg(a, p) * kDeg, t12 = BearingDeg(a, b) * kDeg;
    return std::fabs(std::asin(std::sin(d13) * std::sin(t13 - t12)) * kEarthNm);
}

// Spherical Lambert Conformal Conic. Output in km, +x east, +y north.
struct LCC {
    double n = 0, F = 0, rho0 = 0, lon0 = 0;

    void Init(double lat0, double lon0deg, double lat1, double lat2) {
        double p0 = lat0 * kDeg, p1 = lat1 * kDeg, p2 = lat2 * kDeg;
        n = std::log(std::cos(p1) / std::cos(p2)) / std::log(std::tan(kPi / 4 + p2 / 2) / std::tan(kPi / 4 + p1 / 2));
        F = std::cos(p1) * std::pow(std::tan(kPi / 4 + p1 / 2), n) / n;
        rho0 = kEarthKm * F / std::pow(std::tan(kPi / 4 + p0 / 2), n);
        lon0 = lon0deg;
    }

    void Project(double lat, double lon, double& x, double& y) const {
        double rho = kEarthKm * F / std::pow(std::tan(kPi / 4 + lat * kDeg / 2), n);
        double th = n * (lon - lon0) * kDeg;
        x = rho * std::sin(th);
        y = rho0 - rho * std::cos(th);
    }
};

// Sun elevation in degrees above the horizon (low-precision solar formula, ~0.1 deg; plenty
// for day/night icons and "is it dark enough for the northern lights").
inline double SunElevationDeg(LL at, double epochUtc) {
    double d = epochUtc / 86400.0 + 2440587.5 - 2451545.0;  // days since J2000.0
    double g = NormDeg(357.529 + 0.98560028 * d) * kDeg;
    double q = NormDeg(280.459 + 0.98564736 * d);
    double L = NormDeg(q + 1.915 * std::sin(g) + 0.020 * std::sin(2 * g)) * kDeg;
    double e = (23.439 - 0.00000036 * d) * kDeg;
    double ra = std::atan2(std::cos(e) * std::sin(L), std::cos(L));
    double dec = std::asin(std::sin(e) * std::sin(L));
    double gmst = NormDeg((18.697374558 + 24.06570982441908 * d) * 15.0);
    double ha = (gmst + at.lon) * kDeg - ra;
    double lat = at.lat * kDeg;
    return std::asin(std::sin(lat) * std::sin(dec) + std::cos(lat) * std::cos(dec) * std::cos(ha)) / kDeg;
}

}  // namespace Geo
