#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    bool Consistent(const FlightState& s, const Aircraft& a, double now, bool idMatch, double& score)
    {
        if (!s.Geo())
            return false;
        Geo::LL p = a.Ll(), o = s.From->Ll(), d = s.To->Ll();
        double dO = Geo::DistNm(p, o), dD = Geo::DistNm(p, d), total = std::max(1.0, Geo::DistNm(o, d));

        bool ground = OnGroundNear(a, dO < dD ? s.From : s.To);
        if (ground)
        {
            if (!idMatch)
                return false; // too ambiguous without an ID
            if (dO < 6 && s.Phase == Phase::Scheduled)
            {
                if (now < s.SchedDep - 4 * 3600)
                    return false;
                score = std::fabs(now - s.SchedDep) / 60.0 * 0.3;
                return true;
            }
            if (dD < 6 && (s.Phase == Phase::Airborne || s.Phase == Phase::Approach))
            {
                score = 0;
                return true;
            }
            // Already parked at the destination well after departure time (e.g. the app was off).
            if (dD < 6 && s.Phase == Phase::Scheduled && now > s.SchedDep + 0.5 * s.BlockSec())
            {
                score = 5;
                return true;
            }
            return false;
        }

        // Still short of this leg's origin (e.g. PAG4330 flying Toronto -> North Bay before its
        // North Bay -> Detour Lake leg): not this leg yet.
        if (dO > 3 && std::fabs(Geo::AngleDiff(Geo::BearingDeg(o, p), Geo::BearingDeg(o, d))) > 100)
            return false;

        double xt = Geo::CrossTrackNm(o, d, p);
        double brg = Geo::BearingDeg(p, d);
        double diff = a.HasTrack ? std::fabs(Geo::AngleDiff(a.Track, brg)) : 0;
        if (dD > 12 && diff > 100)
            return false; // flying away from this leg's destination

        if (idMatch)
        {
            if (xt > 150 && dO > 40 && dD > 40)
                return false;
        }
        else
        {
            if (s.Phase != Phase::Scheduled && s.Phase != Phase::Airborne &&
                s.Phase != Phase::Approach)
                return false;
            if (xt > 15 || (dD > 15 && diff > 30))
                return false;
            if (a.HasAlt && a.AltFt > 28000)
                return false;
            if (dO + dD > total * 1.08 + 8)
                return false;
            if (now < s.SchedDep - 3600 || now > s.SchedArr + 2 * 3600)
                return false;
            // Near the big airports many flights share the same heading (Toronto -> North Bay /
            // Sudbury / Timmins), so only pair by route where traffic is sparse: inbound close to
            // the mine, or just after leaving it. Once paired, keep following the same aircraft.
            const Config::Airport* home = Config::g_Settings.Home();
            bool sticky = s.AutoMatched && s.Hex == a.Hex;
            bool nearDest = s.To == home && dD < Config::g_Settings.AutoMatchWithinNm;
            bool leavingHome = s.From == home && dO < 40;
            if (!sticky && !nearDest && !leavingHome)
                return false;
        }

        double frac = std::clamp(dO / total, 0.0, 1.0);
        double expected = s.SchedDep + frac * s.BlockSec();
        double timeErrMin = std::fabs(now - expected) / 60.0;
        score = xt * 0.5 + diff * 0.1 + timeErrMin * 0.3 + (idMatch ? 0 : 20);
        return true;
    }

    void ApplyFix(FlightState& s, const Aircraft& a, double now)
    {
        s.Hex = a.Hex;
        s.HasFix = true;
        s.LastPos = a.Ll();
        s.LastPosTime = a.PosTime;
        s.LastAlt = a.HasAlt ? a.AltFt : 0;
        s.LastGs = a.HasGs ? a.Gs : 0;
        s.LastTrack = a.Track;
        s.FromFlightAware = a.Source == L"FLIGHTAWARE";
        s.SignalLost = Lost(a.PosTime, now, s.FromFlightAware);

        Geo::LL p = a.Ll();
        double dO = Geo::DistNm(p, s.From->Ll()), dD = Geo::DistNm(p, s.To->Ll());
        double total = std::max(1.0, Geo::DistNm(s.From->Ll(), s.To->Ll()));
        bool ground = OnGroundNear(a, dO < dD ? s.From : s.To);
        RecordTrack(s, p, ground, now);

        switch (s.Phase)
        {
            case Phase::Scheduled:
                if (ground && dD < 6 && dO > 6)
                {
                    s.Phase = Phase::Landed;
                    s.ActualArr = now;
                    s.ArrivalEstimated = true;
                    s.ArrivalTimeUnknown = true;
                    s.Progress = 1;
                }
                else if (!ground && dO > 1.5)
                {
                    s.Phase = Phase::Airborne;
                    // First seen already well away from the field: back-calculate wheels-up.
                    double gs = std::max(a.HasGs ? a.Gs : 0.0, 120.0);
                    s.ActualDep = dO > 8 ? a.PosTime - dO / gs * 3600.0 - 60 : a.PosTime;
                    s.ActualDep = std::max(s.ActualDep, s.SchedDep - 3 * 3600);
                }
                break;
            case Phase::Airborne:
            case Phase::Approach:
                if (ground && dD < 6)
                {
                    s.Phase = Phase::Landed;
                    s.ActualArr = a.PosTime;
                    s.ArrivalEstimated = false;
                    s.Progress = 1;
                }
                else if (dD < 15 && (!a.HasAlt || a.AltFt < s.To->ElevFt + 6000))
                {
                    s.Phase = Phase::Approach;
                }
                else if (dD >= 18)
                {
                    s.Phase = Phase::Airborne;
                }
                break;
            default:
                break;
        }

        if (s.Phase == Phase::Airborne || s.Phase == Phase::Approach)
        {
            double raw = a.PosTime + RemainingSec(dD, a.HasGs ? a.Gs : 0);
            if (s.Eta <= 0)
            {
                s.Eta = raw;
            }
            else
            {
                double dt = std::max(0.0, now - s.LastEtaUpdate);
                s.Eta += (raw - s.Eta) * (1.0 - std::exp(-dt / 40.0));
            }
            s.LastEtaUpdate = now;
            s.Progress = std::clamp(1.0 - dD / total, 0.0, 1.0);
        }
    }

    void NoFix(FlightState& s, double now)
    {
        if (s.Phase != Phase::Airborne && s.Phase != Phase::Approach)
            return;
        if (!s.Geo())
            return; // FlightAware-only flight: Estimate() handles it
        double total = std::max(1.0, Geo::DistNm(s.From->Ll(), s.To->Ll()));
        if (!s.HasFix)
        {
            // Departed (by hand or per FlightAware) but never seen: follow the estimate.
            double dep = s.ActualDep > 0 ? s.ActualDep : s.SchedDep;
            if (s.Eta <= 0)
                s.Eta = (s.HasProv && s.Prov.EstIn > 0) ? s.Prov.EstIn : dep + s.BlockSec();
            s.Progress = std::clamp((now - dep) / std::max(60.0, s.Eta - dep), 0.0, 1.0);
            if (now > s.Eta + 20 * 60)
            {
                s.Phase = Phase::Landed;
                s.ActualArr = s.Eta;
                s.ArrivalEstimated = true;
            }
            return;
        }
        double age = now - s.LastPosTime;
        if (Lost(s.LastPosTime, now, s.FromFlightAware))
            s.SignalLost = true;
        double dLast = Geo::DistNm(s.LastPos, s.To->Ll());
        double gs = std::max(s.LastGs, 90.0);
        double dNow = std::max(0.0, dLast - gs * age / 3600.0);
        s.Progress = std::clamp(1.0 - dNow / total, 0.0, 1.0);
        if (!s.SignalLost)
            return;
        if (dNow < 15)
            s.Phase = Phase::Approach;

        double eta = s.Eta > 0 ? s.Eta : s.LastPosTime + RemainingSec(dLast, gs);
        // ADS-B normally ends ~25 NM out at a remote strip. Low and close when it dropped out:
        // keep counting down and call the landing at the estimate.
        bool lowAndClose = dLast < Config::g_Settings.LostSignalLandedNm && s.LastAlt < s.To->ElevFt + 12000;
        if ((lowAndClose && now >= eta + 60) || now > eta + 20 * 60)
        {
            s.Phase = Phase::Landed;
            s.ActualArr = eta;
            s.ArrivalEstimated = true;
            s.Progress = 1;
        }
    }
}
