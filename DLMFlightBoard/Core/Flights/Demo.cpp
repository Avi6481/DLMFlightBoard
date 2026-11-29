#include "Core/Flights/Demo.h"

#include "Core/Common/Common.h"

namespace Core::Flights
{

namespace {
constexpr double kStep = 5.0;  // integration step, seconds

// What the live feed can't see around the strip (measured on real PAG approaches, Nov 2026).
constexpr double kGapNm = 25.0;
constexpr double kGapFt = 11000.0;

double Smooth(double x) {
    x = std::clamp(x, 0.0, 1.0);
    return x * x * (3 - 2 * x);
}

double SpeedAt(double dO, double dD, double cruise) {
    double edge = std::min(dO, dD);
    return 130.0 + (cruise - 130.0) * Smooth(edge / 35.0);
}

// Every leg touching the mine on Thursday 12 Nov 2026 (docs/cdt9-flights-nov-2026.csv):
// recorded wheels-up and landing, local time. Airframes follow the rotation (the aircraft that
// lands as PAG 4330 leaves as PAG 4331, and so on); hex codes are stand-ins.
struct Recorded {
    const char* callsign;
    const char* from;
    const char* to;
    int off, on;      // minutes after midnight
    double cruiseAlt;
    const char* hex;
};
const Recorded kDay[] = {
    {"PAG4101", "CDT9", "CYTS", 7 * 60 + 24, 8 * 60 + 1, 14000, "c0a401"},
    {"PAG4330", "CYYB", "CDT9", 9 * 60 + 25, 10 * 60 + 23, 19000, "c0a433"},
    {"PAG4120", "CYTS", "CDT9", 14 * 60 + 31, 15 * 60 + 3, 15000, "c0a412"},
    {"PAG4331", "CDT9", "CYYB", 15 * 60 + 12, 16 * 60 + 19, 19000, "c0a433"},
    {"PAG4121", "CDT9", "CYTS", 16 * 60 + 46, 17 * 60 + 18, 14000, "c0a412"},
    {"PAG4140", "CYTS", "CDT9", 18 * 60 + 11, 18 * 60 + 44, 15000, "c0a414"},
    {"PAG4141", "CDT9", "CYTS", 19 * 60 + 39, 20 * 60 + 5, 14000, "c0a414"},
};
}  // namespace

LocalDate DemoWorld::ReplayDay() {
    LocalDate d;
    d.year = 2026;
    d.month = 11;
    d.day = 12;
    d.wday = 4;  // Thursday
    return d;
}

int DemoWorld::DefaultStartMinutes() { return 14 * 60 + 40; }

double DemoWorld::FlightTime(const Plan& p) const {
    double total = Geo::DistNm(p.from, p.to), s = 0, t = 0;
    while (s < total && t < 6 * 3600) {
        s += SpeedAt(s, total - s, p.cruiseKt) * kStep / 3600.0;
        t += kStep;
    }
    return t;
}

DemoWorld::Kin DemoWorld::State(const Plan& p, double now) const {
    Kin k;
    double t = now - p.takeoff;
    if (t < 0 || now >= p.landing) return k;
    double total = Geo::DistNm(p.from, p.to);
    double s = 0, tt = 0;
    while (tt + kStep <= t && s < total) {
        s += SpeedAt(s, total - s, p.cruiseKt) * kStep / 3600.0;
        tt += kStep;
    }
    if (s < total) s += SpeedAt(s, total - s, p.cruiseKt) * (t - tt) / 3600.0;
    if (s >= total) return k;
    double dO = s, dD = total - s;
    k.airborne = true;
    k.pos = Geo::Intermediate(p.from, p.to, s / total);
    k.gs = SpeedAt(dO, dD, p.cruiseKt);
    k.track = Geo::BearingDeg(k.pos, p.to);
    double climb = p.fromElev + 600 * dO, desc = p.toElev + 320 * dD;
    k.alt = std::min({p.cruiseAlt, climb, desc});
    k.vs = climb < p.cruiseAlt && climb <= desc ? 1500 : (desc < p.cruiseAlt && desc < climb ? -1000 : 0);
    return k;
}

void DemoWorld::Build(const Config::Settings& s) {
    plans_.clear();
    const Config::Airport* home = s.Home();
    if (!home) return;
    home_ = home->ll();
    LocalDate day = ReplayDay();
    for (const auto& r : kDay) {
        const Config::Airport* from = s.FindAirport(r.from);
        const Config::Airport* to = s.FindAirport(r.to);
        if (!from || !to) continue;
        Plan p;
        p.hex = r.hex;
        p.callsign = r.callsign;
        p.type = "DH8C";
        p.from = from->ll();
        p.to = to->ll();
        p.fromElev = from->elevFt;
        p.toElev = to->elevFt;
        p.cruiseAlt = r.cruiseAlt;
        p.takeoff = LocalEpoch(day, r.off);
        p.landing = LocalEpoch(day, r.on);
        // Pick the cruise speed that makes the simulated flight take exactly the recorded time.
        double want = p.landing - p.takeoff, lo = 140, hi = 420;
        for (int i = 0; i < 30; ++i) {
            p.cruiseKt = (lo + hi) / 2;
            (FlightTime(p) > want ? lo : hi) = p.cruiseKt;
        }
        plans_.push_back(p);
    }
}

double DemoWorld::FirstTakeoff() const {
    double t = 0;
    for (const auto& p : plans_)
        if (t == 0 || p.takeoff < t) t = p.takeoff;
    return t;
}

std::vector<Aircraft> DemoWorld::Sample(double now) const {
    std::vector<Aircraft> out;
    for (const auto& p : plans_) {
        Kin k = State(p, now);
        if (!k.airborne) continue;  // the feed never sees these Dash 8s on the ground
        if (Geo::DistNm(k.pos, home_) < kGapNm && k.alt < kGapFt) continue;  // coverage gap at the mine
        Aircraft a;
        a.hex = p.hex;
        a.callsign = p.callsign;
        a.type = p.type;
        a.lat = k.pos.lat;
        a.lon = k.pos.lon;
        a.hasPos = true;
        a.posTime = now;
        a.lastSeen = now;
        a.altFt = k.alt;
        a.hasAlt = true;
        a.gs = k.gs;
        a.hasGs = true;
        a.track = k.track;
        a.hasTrack = true;
        a.vsFpm = k.vs;
        out.push_back(a);
    }
    return out;
}
}
