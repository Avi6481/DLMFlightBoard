#include "Common.hpp"
#include "Demo.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Board/BoardData.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"

namespace Features::Flights::Demo
{
    static constexpr double StepSec = 5.0; // integration step, seconds

    // What the live feed can't see around the strip (measured on real PAG approaches, Nov 2026).
    static constexpr double GapNm = 25.0;
    static constexpr double GapFt = 11000.0;

    static double Smooth(double x)
    {
        x = std::clamp(x, 0.0, 1.0);
        return x * x * (3 - 2 * x);
    }

    static double SpeedAt(double dO, double dD, double cruise)
    {
        double edge = std::min(dO, dD);
        return 130.0 + (cruise - 130.0) * Smooth(edge / 35.0);
    }

    // Every leg touching the mine on Thursday 12 Nov 2026 (docs/cdt9-flights-nov-2026.csv):
    // recorded wheels-up and landing, local time. Airframes follow the rotation (the aircraft that
    // lands as PAG 4330 leaves as PAG 4331, and so on); hex codes are stand-ins.
    struct Recorded
    {
        const char* Callsign;
        const char* From;
        const char* To;
        int Off, On; // minutes after midnight
        double CruiseAlt;
        const char* Hex;
    };
    static const Recorded RecordedLegs[] = {
        {"PAG4101", "CDT9", "CYTS", 7 * 60 + 24, 8 * 60 + 1, 14000, "c0a401"},
        {"PAG4330", "CYYB", "CDT9", 9 * 60 + 25, 10 * 60 + 23, 19000, "c0a433"},
        {"PAG4120", "CYTS", "CDT9", 14 * 60 + 31, 15 * 60 + 3, 15000, "c0a412"},
        {"PAG4331", "CDT9", "CYYB", 15 * 60 + 12, 16 * 60 + 19, 19000, "c0a433"},
        {"PAG4121", "CDT9", "CYTS", 16 * 60 + 46, 17 * 60 + 18, 14000, "c0a412"},
        {"PAG4140", "CYTS", "CDT9", 18 * 60 + 11, 18 * 60 + 44, 15000, "c0a414"},
        {"PAG4141", "CDT9", "CYTS", 19 * 60 + 39, 20 * 60 + 5, 14000, "c0a414"},
    };

    struct Plan
    {
        std::string Hex, Callsign, Type;
        Geo::LL From, To;
        double FromElev = 0, ToElev = 0;
        double Takeoff = 0, Landing = 0; // epochs, from the recording
        double CruiseKt = 260, CruiseAlt = 15000;
    };

    struct Kin
    {
        bool Airborne = false;
        Geo::LL Pos;
        double Alt = 0, Gs = 0, Track = 0, Vs = 0;
    };

    bool Enabled = false;

    static std::vector<Plan> s_Plans;
    static Geo::LL s_Home;
    static double s_NextSample = 0;

    LocalDate ReplayDay()
    {
        LocalDate d;
        d.Year = 2026;
        d.Month = 11;
        d.Day = 12;
        d.Wday = 4; // Thursday
        return d;
    }

    int DefaultStartMinutes()
    {
        return 14 * 60 + 40;
    }

    static double FlightTime(const Plan& p)
    {
        double total = Geo::DistNm(p.From, p.To), s = 0, t = 0;
        while (s < total && t < 6 * 3600)
        {
            s += SpeedAt(s, total - s, p.CruiseKt) * StepSec / 3600.0;
            t += StepSec;
        }
        return t;
    }

    static Kin State(const Plan& p, double now)
    {
        Kin k;
        double t = now - p.Takeoff;
        if (t < 0 || now >= p.Landing)
            return k;
        double total = Geo::DistNm(p.From, p.To);
        double s = 0, tt = 0;
        while (tt + StepSec <= t && s < total)
        {
            s += SpeedAt(s, total - s, p.CruiseKt) * StepSec / 3600.0;
            tt += StepSec;
        }
        if (s < total)
            s += SpeedAt(s, total - s, p.CruiseKt) * (t - tt) / 3600.0;
        if (s >= total)
            return k;
        double dO = s, dD = total - s;
        k.Airborne = true;
        k.Pos = Geo::Intermediate(p.From, p.To, s / total);
        k.Gs = SpeedAt(dO, dD, p.CruiseKt);
        k.Track = Geo::BearingDeg(k.Pos, p.To);
        double climb = p.FromElev + 600 * dO, desc = p.ToElev + 320 * dD;
        k.Alt = std::min({p.CruiseAlt, climb, desc});
        k.Vs = climb < p.CruiseAlt && climb <= desc ? 1500 : (desc < p.CruiseAlt && desc < climb ? -1000 : 0);
        return k;
    }

    void Build()
    {
        s_Plans.clear();
        const Config::Airport* home = Config::g_Settings.Home();
        if (!home)
            return;
        s_Home = home->Ll();
        LocalDate day = ReplayDay();
        for (const auto& r : RecordedLegs)
        {
            const Config::Airport* from = Config::g_Settings.FindAirport(r.From);
            const Config::Airport* to = Config::g_Settings.FindAirport(r.To);
            if (!from || !to)
                continue;
            Plan p;
            p.Hex = r.Hex;
            p.Callsign = r.Callsign;
            p.Type = "DH8C";
            p.From = from->Ll();
            p.To = to->Ll();
            p.FromElev = from->ElevFt;
            p.ToElev = to->ElevFt;
            p.CruiseAlt = r.CruiseAlt;
            p.Takeoff = LocalEpoch(day, r.Off);
            p.Landing = LocalEpoch(day, r.On);
            // Pick the cruise speed that makes the simulated flight take exactly the recorded time.
            double want = p.Landing - p.Takeoff, lo = 140, hi = 420;
            for (int i = 0; i < 30; ++i)
            {
                p.CruiseKt = (lo + hi) / 2;
                (FlightTime(p) > want ? lo : hi) = p.CruiseKt;
            }
            s_Plans.push_back(p);
        }
    }

    double FirstTakeoff()
    {
        double t = 0;
        for (const auto& p : s_Plans)
            if (t == 0 || p.Takeoff < t)
                t = p.Takeoff;
        return t;
    }

    std::vector<Aircraft> Sample(double now)
    {
        std::vector<Aircraft> out;
        for (const auto& p : s_Plans)
        {
            Kin k = State(p, now);
            if (!k.Airborne)
                continue; // the feed never sees these Dash 8s on the ground
            if (Geo::DistNm(k.Pos, s_Home) < GapNm && k.Alt < GapFt)
                continue; // coverage gap at the mine
            Aircraft a;
            a.Hex = p.Hex;
            a.Callsign = p.Callsign;
            a.Type = p.Type;
            a.Lat = k.Pos.Lat;
            a.Lon = k.Pos.Lon;
            a.HasPos = true;
            a.PosTime = now;
            a.LastSeen = now;
            a.AltFt = k.Alt;
            a.HasAlt = true;
            a.Gs = k.Gs;
            a.HasGs = true;
            a.Track = k.Track;
            a.HasTrack = true;
            a.VsFpm = k.Vs;
            out.push_back(a);
        }
        return out;
    }

    // The last couple of minutes run with notifications on, so whatever just happened shows up.
    void Preroll(double now)
    {
        double quietUntil = now - 120;
        double from = std::min(now - 175 * 60.0, FirstTakeoff() - 600);
        for (double t = from; t < now; t += 10)
        {
            Traffic::Ingest(Sample(t), L"DEMO", t);
            if (t < quietUntil)
            {
                Tracker::Update(t, Traffic::Snapshot(), true);
                Tracker::TakeEvents();
            }
            else
                BoardData::Step(t, Traffic::Snapshot());
        }
        s_NextSample = 0;
    }

    void Tick(double now)
    {
        if (!Enabled || now < s_NextSample)
            return;

        Traffic::Ingest(Sample(now), L"DEMO", now);
        s_NextSample = now + 2.0;
    }
}
