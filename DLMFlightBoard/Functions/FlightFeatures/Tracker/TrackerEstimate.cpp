#include "Common.hpp"
#include "Tracker.h"
#include "TrackerInternal.h"

namespace Features::Flights::Tracker
{
    // Seconds to touchdown, fitted to 21 real CDT9 approaches (Nov 2026): mean error +-0.5 min
    // (the earlier fixed allowance ran ~2 min late). Far out the aircraft is often still climbing,
    // so its momentary ground speed under-reads; use at least the typical cruise speed there.
    double RemainingSec(double distNm, double gsKt)
    {
        double v = gsKt > 80 ? gsKt : Config::g_Settings.DefaultCruiseKt;
        if (distNm > 55)
            v = std::max(v, Config::g_Settings.DefaultCruiseKt);
        double shape = distNm >= 25 ? 1.0 : 0.4 + 0.6 * std::max(0.0, distNm - 3.0) / 22.0;
        return distNm / v * 3600.0 + Config::g_Settings.ApproachPadMin * 60.0 * shape;
    }

    const FlightState* InboundOf(const FlightState& s)
    {
        if (!s.Def.Inbound.empty())
        {
            for (const auto& kv : g_States)
            {
                const FlightState& o = kv.second;
                if (&o != &s && o.Def.Flight == s.Def.Inbound && o.Date.Key() == s.Date.Key())
                    return &o;
            }
            return nullptr;
        }
        if (s.Def.Registration.empty())
            return nullptr;
        const FlightState* best = nullptr;
        for (const auto& kv : g_States)
        {
            const FlightState& o = kv.second;
            if (&o == &s || o.Def.Registration != s.Def.Registration || o.Def.To != s.Def.From)
                continue;
            if (o.SchedArr > s.SchedDep)
                continue;
            if (!best || o.SchedArr > best->SchedArr)
                best = &o;
        }
        return best;
    }

    const FlightState* OutboundOf(const FlightState& s)
    {
        for (const auto& kv : g_States)
        {
            const FlightState& o = kv.second;
            if (&o != &s && o.Phase != Phase::Cancelled && InboundOf(o) == &s)
                return &o;
        }
        return nullptr;
    }

    void Estimate(FlightState& s, double now, bool feedHealthy)
    {
        const std::string& st = s.Def.Status;
        double manualDep = s.Def.EstDepMin >= 0 ? LocalEpoch(s.Date, s.Def.EstDepMin) : 0;
        double manualArr = s.Def.EstArrMin >= 0 ? LocalEpoch(s.Date, s.Def.EstArrMin) : 0;

        if (st == "CANCELLED" || st == "CANCELED")
        {
            s.Phase = Phase::Cancelled;
            return;
        }
        if (s.Phase == Phase::Cancelled)
            s.Phase = Phase::Scheduled; // no longer cancelled

        if (s.HasProv)
        {
            const ProviderFlight& p = s.Prov;
            if (p.Cancelled && st.empty())
            {
                s.Phase = Phase::Cancelled;
                return;
            }
            if (p.ActIn > 0)
            {
                s.Phase = Phase::Landed;
                s.ActualArr = p.ActIn;
                if (p.ActOut > 0)
                    s.ActualDep = p.ActOut;
                s.ArrivalEstimated = false;
                s.ArrivalTimeUnknown = false;
                s.Progress = 1;
            }
            else if (p.ActOut > 0 && s.Phase == Phase::Scheduled)
            {
                s.Phase = Phase::Airborne;
                s.ActualDep = p.ActOut;
            }
            if ((s.Phase == Phase::Airborne || s.Phase == Phase::Approach) && !s.HasFix && p.EstIn > 0)
                s.Eta = p.EstIn;
        }

        if ((st == "LANDED" || st == "ARRIVED") && s.Phase != Phase::Landed)
        {
            s.Phase = Phase::Landed;
            if (s.ActualArr <= 0)
                s.ActualArr = manualArr > 0 ? manualArr : s.SchedArr;
            s.ArrivalEstimated = true;
        }
        if (st == "DEPARTED" && s.Phase == Phase::Scheduled)
        {
            s.Phase = Phase::Airborne;
            s.ActualDep = manualDep > 0 ? manualDep : s.SchedDep;
        }

        switch (s.Phase)
        {
            case Phase::Scheduled:
            {
                double provDep = (s.HasProv && s.Prov.EstOut > 0) ? s.Prov.EstOut : 0;
                double dep = manualDep > 0 ? manualDep : (provDep > 0 ? provDep : s.SchedDep);
                if (const FlightState* in = InboundOf(s))
                {
                    if (in->Phase != Phase::Cancelled)
                    {
                        double inArr = in->Phase == Phase::Landed ? in->ActualArr : in->EstArr;
                        dep = std::max(dep, inArr + Config::g_Settings.TurnaroundMin * 60.0);
                    }
                }
                // A trackable flight that should have left but hasn't been seen airborne is running late.
                // (With FlightAware data the estimate above already says so.)
                bool trackable = (s.HasIds() || s.AutoMatched) && feedHealthy && !s.HasProv && !s.IsAuto;
                s.NoUpdate = false;
                if (trackable && st.empty() && manualDep <= 0 && now > s.SchedDep + 3 * 3600)
                {
                    s.NoUpdate = true; // hours late and never seen: stop guessing
                    s.EstDep = s.SchedDep;
                    s.EstArr = s.SchedArr;
                    break;
                }
                if (trackable && st != "ON TIME" && now > dep + Config::g_Settings.DepartureGraceMin * 60.0)
                    dep = now + 5 * 60.0;
                s.EstDep = dep;
                if (manualArr > 0)
                    s.EstArr = std::max(manualArr, dep + 60);
                else if (s.HasProv && s.Prov.EstIn > 0 && dep <= provDep + 60)
                    s.EstArr = s.Prov.EstIn;
                else
                    s.EstArr = dep + s.BlockSec();
                break;
            }
            case Phase::Airborne:
            case Phase::Approach:
            case Phase::Landed:
            {
                // We see wheels-up; the board shows when it left the stand. At CDT9 that is ~10 min
                // earlier (measured), so a normal departure doesn't read as late.
                double taxi = s.From == Config::g_Settings.Home() ? Config::g_Settings.TaxiOutMin * 60.0 : 0.0;
                s.EstDep = s.ActualDep > 0 ? s.ActualDep - taxi : s.SchedDep;
                if (s.Phase == Phase::Landed)
                    s.EstArr = s.ActualArr;
                else
                    s.EstArr = s.Eta > 0 ? s.Eta : s.EstDep + s.BlockSec();
                break;
            }
            default:
                break;
        }
    }
}
