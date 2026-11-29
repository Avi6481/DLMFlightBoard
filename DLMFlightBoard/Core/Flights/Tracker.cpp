#include "Core/Flights/Tracker.h"

#include <set>

#include "Core/Common/Lang.h"
#include <unordered_map>

namespace Core::Flights
{
    static std::string DateString(const LocalDate& d)
    {
        char buf[16];
        sprintf_s(buf, "%04d-%02d-%02d", d.Year, d.Month, d.Day);
        return buf;
    }

    static std::string DateKey(const LocalDate& d)
    {
        char buf[16];
        sprintf_s(buf, "%04d%02d%02d", d.Year, d.Month, d.Day);
        return buf;
    }

    static LocalDate AddDays(const LocalDate& d, int days)
    {
        return LocalDateOf(LocalEpoch(d, 12 * 60 + days * 1440));
    }

    static bool OnGroundNear(const Aircraft& a, const Config::Airport* ap)
    {
        if (a.OnGround)
            return true;
        if (a.HasGs && a.Gs < 45)
        {
            if (!a.HasAlt)
                return true;
            double elev = ap ? ap->ElevFt : 0;
            return a.AltFt < elev + 400;
        }
        return false;
    }

    static std::wstring City(const Config::Airport* a)
    {
        return a ? TitleCase(a->City) : std::wstring(L"?");
    }

    // ====================================================================== formatting

    std::wstring FormatAltitude(double ft)
    {
        wchar_t buf[32];
        if (ft >= 18000)
        {
            swprintf_s(buf, L"FL%03d", (int)std::lround(ft / 100.0));
        }
        else
        {
            int r = (int)std::lround(ft / 100.0) * 100;
            if (r >= 1000)
                swprintf_s(buf, Lang::T(L"%d,%03d FT", L"%d %03d PI"), r / 1000, r % 1000);
            else
                swprintf_s(buf, Lang::T(L"%d FT", L"%d PI"), r);
        }
        return buf;
    }

    std::wstring FormatIdent(const std::string& ident)
    {
        std::string s = Trim(ident);
        size_t i = 0;
        while (i < s.size() && !isdigit((unsigned char)s[i]))
            ++i;
        if (i == 0 || i == s.size())
            return Widen(s);
        return Widen(s.substr(0, i) + " " + s.substr(i));
    }

    std::wstring AircraftName(const std::string& t)
    {
        static const std::pair<const char*, const wchar_t*> s_Names[] = {
            {"DH8A", L"Dash 8-100"},
            {"DH8B", L"Dash 8-200"},
            {"DH8C", L"Dash 8-300"},
            {"DH8D", L"Dash 8-400"},
            {"B190", L"Beech 1900"},
            {"BE20", L"King Air 200"},
            {"B350", L"King Air 350"},
            {"BE9L", L"King Air 90"},
            {"SW4", L"Metro"},
            {"PC12", L"Pilatus PC-12"},
            {"AT72", L"ATR 72"},
            {"AT43", L"ATR 42"},
            {"SF34", L"Saab 340"},
            {"CRJ2", L"CRJ-200"},
            {"DHC6", L"Twin Otter"},
            {"B737", L"Boeing 737"},
        };
        for (const auto& n : s_Names)
            if (t == n.first)
                return n.second;
        return Widen(t);
    }

    std::wstring TitleCase(const std::wstring& s)
    {
        std::wstring out = s;
        bool start = true;
        for (auto& c : out)
        {
            if (iswalpha(c))
            {
                c = start ? towupper(c) : towlower(c);
                start = false;
            }
            else
            {
                start = (c == L' ' || c == L'-' || c == L'/' || c == L'.');
            }
        }
        return out;
    }

    // ====================================================================== setup

    void Tracker::SetSchedule(const Config::Schedule& sched)
    {
        m_Sched = sched;
        m_Dirty = true;
    }

    void Tracker::SetProviderFlights(std::vector<ProviderFlight> flights)
    {
        m_Prov = std::move(flights);
        m_Dirty = true;
    }

    std::vector<FlightEvent> Tracker::TakeEvents()
    {
        std::vector<FlightEvent> out;
        out.swap(m_Events);
        return out;
    }

    void Tracker::Emit(const std::function<std::wstring()>& make, Tone tone, EventKind kind)
    {
        if (!m_EventsArmed)
            return;
        FlightEvent e;
        e.Tone = tone;
        e.Kind = kind;
        {
            Lang::Scope en(Lang::Language::En);
            e.Text = make();
        }
        {
            Lang::Scope fr(Lang::Language::Fr);
            e.TextFr = make();
        }
        m_Events.push_back(std::move(e));
    }

    const Config::Airport* Tracker::AirportFor(const std::string& code, const std::wstring& city)
    {
        if (const Config::Airport* a = m_Settings->FindAirport(code))
            return a;
        for (const auto& a : m_ExtraAirports)
            if (a.Code == code)
                return &a;
        Config::Airport a;
        a.Code = code;
        a.City = city.empty() ? Widen(code) : city;
        a.Name = TitleCase(a.City);
        a.HasCoords = false;
        a.ShowOnMap = false;
        m_ExtraAirports.push_back(a);
        Log(L"airport %S is not in settings.json - its flights are listed but not drawn on the map", code.c_str());
        return &m_ExtraAirports.back();
    }

    void Tracker::Instantiate(double now)
    {
        LocalDate today = LocalDateOf(now);
        if (!m_Dirty && today.Key() == m_InstantiatedDay)
            return;
        m_Dirty = false;
        m_InstantiatedDay = today.Key();
        const Config::Airport* home = m_Settings->Home();
        LocalDate yesterday = AddDays(today, -1);

        auto restore = [&](FlightState& s)
        {
            auto r = m_Restored.find(s.Key);
            if (r == m_Restored.end())
                return;
            if (r->second.Cancelled)
            {
                s.Phase = Phase::Cancelled; // already logged; stays cancelled while the data says so
                return;
            }
            s.Phase = Phase::Landed;
            s.ActualDep = r->second.ActualDep;
            s.ActualArr = r->second.ActualArr > 0 ? r->second.ActualArr : s.SchedArr;
            s.ArrivalEstimated = r->second.Estimated;
            s.Progress = 1;
        };

        std::set<std::string> keep;
        // 1. Hand-entered schedule (schedule.json).
        for (int offset = -1; offset <= 0; ++offset)
        {
            LocalDate d = AddDays(today, offset);
            std::string ds = DateString(d);
            for (const auto& f : m_Sched.Flights)
            {
                if (!f.Date.empty())
                {
                    if (f.Date != ds)
                        continue;
                }
                else if (!f.Days.empty())
                {
                    if (std::find(f.Days.begin(), f.Days.end(), d.Wday) == f.Days.end())
                        continue;
                }
                double dep = LocalEpoch(d, f.DepMin);
                double arr = LocalEpoch(d, f.ArrMin);
                if (offset < 0 && arr + 6 * 3600 < now)
                    continue;
                std::string key = f.Flight + "|" + DateKey(d);
                keep.insert(key);
                FlightState& s = m_States[key];
                bool fresh = s.Key.empty();
                s.Key = key;
                s.Def = f;
                s.Date = d;
                s.From = m_Settings->FindAirport(f.From);
                s.To = m_Settings->FindAirport(f.To);
                s.SchedDep = dep;
                s.SchedArr = arr;
                s.HasProv = false;
                if (fresh)
                {
                    s.EstDep = dep;
                    s.EstArr = arr;
                    restore(s);
                }
            }
        }

        // 2. FlightAware flights: enrich a matching schedule entry, or add the flight.
        for (auto& kv : m_States)
            if (kv.first.rfind("fa|", 0) != 0)
                kv.second.HasProv = false;
        for (const auto& pf : m_Prov)
        {
            if (!home || (pf.Origin != home->Code && pf.Destination != home->Code))
                continue;
            double dep = pf.SchedOut > 0 ? pf.SchedOut : pf.SchedIn - 3600;
            double arr = pf.SchedIn > 0 ? pf.SchedIn : dep + 3600;
            if (arr + 12 * 3600 < now)
                continue;
            LocalDate d = LocalDateOf(dep);
            FlightState* match = nullptr;
            for (auto& kv : m_States)
            {
                FlightState& s = kv.second;
                if (s.Date.Key() != d.Key() || s.Def.From != pf.Origin || s.Def.To != pf.Destination)
                    continue;
                if (!keep.count(kv.first) && !s.IsAuto)
                    continue;
                bool same = (!s.Def.Callsign.empty() && NormalizeReg(s.Def.Callsign) == NormalizeReg(pf.Callsign)) ||
                            NormalizeReg(s.Def.Flight) == NormalizeReg(pf.Ident);
                if (same)
                {
                    match = &s;
                    break;
                }
            }
            if (match)
            {
                match->HasProv = true;
                match->Prov = pf;
                if (match->Def.Callsign.empty())
                    match->Def.Callsign = pf.Callsign;
                continue;
            }
            std::string key = "fa|" + pf.Id;
            keep.insert(key);
            FlightState& s = m_States[key];
            bool fresh = s.Key.empty();
            s.Key = key;
            s.Def = Config::ScheduledFlight();
            s.Def.Flight = Narrow(FormatIdent(pf.Ident));
            s.Def.From = pf.Origin;
            s.Def.To = pf.Destination;
            s.Def.Callsign = pf.Callsign;
            s.Def.Registration = pf.Registration;
            s.Def.Aircraft = AircraftName(pf.AircraftType);
            s.Date = d;
            s.From = AirportFor(pf.Origin, pf.OriginCity);
            s.To = AirportFor(pf.Destination, pf.DestinationCity);
            s.SchedDep = dep;
            s.SchedArr = arr;
            s.HasProv = true;
            s.Prov = pf;
            if (fresh)
            {
                s.EstDep = dep;
                s.EstArr = arr;
                restore(s);
            }
        }

        // 3. Flights picked up from ADS-B stay until tomorrow.
        for (const auto& kv : m_States)
            if (kv.second.IsAuto && kv.second.Date.Key() >= yesterday.Key())
                keep.insert(kv.first);

        for (auto it = m_States.begin(); it != m_States.end();)
        {
            if (!keep.count(it->first))
                it = m_States.erase(it);
            else
                ++it;
        }
    }

    // ====================================================================== matching

    bool Tracker::Consistent(const FlightState& s, const Aircraft& a, double now, bool idMatch, double& score) const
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
            const Config::Airport* home = m_Settings->Home();
            bool sticky = s.AutoMatched && s.Hex == a.Hex;
            bool nearDest = s.To == home && dD < m_Settings->AutoMatchWithinNm;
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

    // Keeps the path of every flight in or out of home for today's map layer. A point every
    // nautical mile is plenty at map scale and keeps a long day to a few thousand points.
    void Tracker::RecordTrack(const FlightState& s, Geo::LL p, bool ground, double now)
    {
        const Config::Airport* home = m_Settings->Home();
        if (!home || ground || !s.From || !s.To || (s.From != home && s.To != home))
            return;
        int day = LocalDateOf(now).Key();
        if (day != m_TrackDay)
        {
            m_DayTracks.clear();
            m_TrackDay = day;
        }
        TrackLog& t = m_DayTracks[s.Key];
        if (t.Pts.empty())
        {
            t.From = s.From->Code;
            t.To = s.To->Code;
        }
        if (t.Pts.size() >= 1500 || (!t.Pts.empty() && Geo::DistNm(t.Pts.back(), p) < 1.0))
            return;
        t.Pts.push_back(p);
        if (m_OnTrackPoint)
            m_OnTrackPoint(s.Key, t, p);
    }

    void Tracker::BuildTracks(double now, ViewModel& vm) const
    {
        vm.Tracks.clear();
        if (m_TrackDay != LocalDateOf(now).Key())
            return; // yesterday's paths are gone at midnight
        for (const auto& kv : m_DayTracks)
        {
            const TrackLog& t = kv.second;
            if (t.Pts.empty())
                continue;
            DayTrack d;
            d.Key = kv.first;
            d.Pts = t.Pts;
            const Config::Airport* from = m_Settings->FindAirport(t.From);
            const Config::Airport* to = m_Settings->FindAirport(t.To);
            auto it = m_States.find(kv.first);
            const FlightState* s = it == m_States.end() ? nullptr : &it->second;
            // Read back from the log with no flight behind it: only keep paths that really reached
            // or left the mine (not a leg that turned out to land somewhere else).
            if (!s && m_Settings->Home())
            {
                Geo::LL h = m_Settings->Home()->Ll();
                if (std::min(Geo::DistNm(t.Pts.front(), h), Geo::DistNm(t.Pts.back(), h)) > 45)
                    continue;
            }
            // Radar coverage ends well before the strip, so the first / last miles are drawn as a
            // dotted stretch: we know the aircraft flew it, we just didn't see it.
            if (from && from->HasCoords && Geo::DistNm(from->Ll(), t.Pts.front()) > 2.0)
            {
                d.HasStart = true;
                d.Start = from->Ll();
            }
            if (s && s->Phase == Phase::Landed && to && to->HasCoords && Geo::DistNm(t.Pts.back(), to->Ll()) > 2.0)
            {
                d.HasEnd = true;
                d.End = to->Ll();
            }
            if (d.Pts.size() + (d.HasStart ? 1 : 0) + (d.HasEnd ? 1 : 0) < 2)
                continue;
            vm.Tracks.push_back(std::move(d));
        }
    }

    void Tracker::ApplyFix(FlightState& s, const Aircraft& a, double now)
    {
        s.Hex = a.Hex;
        s.HasFix = true;
        s.LastPos = a.Ll();
        s.LastPosTime = a.PosTime;
        s.LastAlt = a.HasAlt ? a.AltFt : 0;
        s.LastGs = a.HasGs ? a.Gs : 0;
        s.LastTrack = a.Track;
        s.SignalLost = now - a.PosTime > 75;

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

    // Seconds to touchdown, fitted to 21 real CDT9 approaches (Nov 2026): mean error +-0.5 min
    // (the earlier fixed allowance ran ~2 min late). Far out the aircraft is often still climbing,
    // so its momentary ground speed under-reads; use at least the typical cruise speed there.
    double Tracker::RemainingSec(double distNm, double gsKt) const
    {
        double v = gsKt > 80 ? gsKt : m_Settings->DefaultCruiseKt;
        if (distNm > 55)
            v = std::max(v, m_Settings->DefaultCruiseKt);
        double shape = distNm >= 25 ? 1.0 : 0.4 + 0.6 * std::max(0.0, distNm - 3.0) / 22.0;
        return distNm / v * 3600.0 + m_Settings->ApproachPadMin * 60.0 * shape;
    }

    void Tracker::NoFix(FlightState& s, double now)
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
        if (age > 75)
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
        bool lowAndClose = dLast < m_Settings->LostSignalLandedNm && s.LastAlt < s.To->ElevFt + 12000;
        if ((lowAndClose && now >= eta + 60) || now > eta + 20 * 60)
        {
            s.Phase = Phase::Landed;
            s.ActualArr = eta;
            s.ArrivalEstimated = true;
            s.Progress = 1;
        }
    }

    const FlightState* Tracker::InboundOf(const FlightState& s) const
    {
        if (!s.Def.Inbound.empty())
        {
            for (const auto& kv : m_States)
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
        for (const auto& kv : m_States)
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

    const FlightState* Tracker::OutboundOf(const FlightState& s) const
    {
        for (const auto& kv : m_States)
        {
            const FlightState& o = kv.second;
            if (&o != &s && o.Phase != Phase::Cancelled && InboundOf(o) == &s)
                return &o;
        }
        return nullptr;
    }

    void Tracker::Estimate(FlightState& s, double now, bool feedHealthy)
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
                        dep = std::max(dep, inArr + m_Settings->TurnaroundMin * 60.0);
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
                if (trackable && st != "ON TIME" && now > dep + m_Settings->DepartureGraceMin * 60.0)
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
                double taxi = s.From == m_Settings->Home() ? m_Settings->TaxiOutMin * 60.0 : 0.0;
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

    // Any flight by a tracked operator (PAG = Perimeter) heading into or out of the mine is added
    // even if nobody typed it into the schedule - free, from ADS-B alone.
    // The airport an aircraft is coming down into, if it's low and descending close to one that
    // isn't home (or already on the ground there). PAG 4310 on 16 Nov 2026 flew north past
    // Sudbury to line up for its runway: pointed at the mine, but landing in Sudbury.
    static const Config::Airport* LandingElsewhere(const Config::Settings& st, const Aircraft& a)
    {
        const Config::Airport* home = st.Home();
        if (!home || !a.HasPos)
            return nullptr;
        if (Geo::DistNm(a.Ll(), home->Ll()) < 40)
            return nullptr;
        for (const auto& ap : st.Airports)
        {
            if (!ap.HasCoords || ap.Code == home->Code)
                continue;
            double d = Geo::DistNm(a.Ll(), ap.Ll());
            if (a.OnGround && d < 5)
                return &ap;
            if (a.OnGround || d > 30 || !a.HasAlt)
                continue;
            double agl = a.AltFt - ap.ElevFt;
            // descending, or low and not climbing (a departure climbing out doesn't count)
            if (agl < 7000 && (a.VsFpm < -300 || (agl < 3000 && a.VsFpm < 200)))
                return &ap;
        }
        return nullptr;
    }

    void Tracker::AutoPickup(double now, const std::vector<const Aircraft*>& live, std::unordered_set<std::string>& usedHex)
    {
        const Config::Airport* home = m_Settings->Home();
        if (!home || m_Settings->CallsignPrefixes.empty())
            return;
        LocalDate today = LocalDateOf(now);
        LocalDate yesterday = AddDays(today, -1);
        for (const Aircraft* a : live)
        {
            if (usedHex.count(a->Hex) || a->Callsign.empty())
                continue;
            bool prefix = false;
            for (const auto& p : m_Settings->CallsignPrefixes)
                if (!p.empty() && a->Callsign.rfind(p, 0) == 0)
                    prefix = true;
            if (!prefix || !a->Airborne() || !a->HasTrack || !a->HasGs || a->Gs < 80 || now - a->PosTime > 90)
                continue;

            // Already on the board under this callsign and still flying?
            bool known = false;
            for (const auto& kv : m_States)
            {
                const FlightState& s = kv.second;
                if (s.Date.Key() < yesterday.Key() || s.Phase == Phase::Landed || s.Phase == Phase::Cancelled)
                    continue;
                if (NormalizeReg(s.Def.Callsign) == a->Callsign)
                    known = true;
            }
            if (known)
                continue;

            Geo::LL p = a->Ll();
            double dHome = Geo::DistNm(p, home->Ll());
            Geo::LL first = a->Trail.empty() ? p : Geo::LL{a->Trail.front().Lat, a->Trail.front().Lon};
            bool inbound = dHome > 3 && dHome < 320 &&
                           std::fabs(Geo::AngleDiff(a->Track, Geo::BearingDeg(p, home->Ll()))) < 20;
            if (inbound && LandingElsewhere(*m_Settings, *a))
                inbound = false; // landing somewhere else first
            if (inbound)
            {
                // A stop on the way (PAG 4330 flies Toronto -> North Bay -> here under one callsign):
                // it isn't coming here yet. It's picked up when it leaves the stop.
                for (const auto& ap : m_Settings->Airports)
                {
                    if (!ap.HasCoords || ap.Code == home->Code)
                        continue;
                    double dAp = Geo::DistNm(p, ap.Ll());
                    if (dAp > 5 && dAp < dHome - 15 &&
                        std::fabs(Geo::AngleDiff(a->Track, Geo::BearingDeg(p, ap.Ll()))) < 12)
                    {
                        inbound = false;
                        break;
                    }
                }
            }
            // Coverage near the strip starts ~25 NM out, so a departure is often first seen there.
            bool outbound = dHome < 120 && Geo::DistNm(first, home->Ll()) < 45 &&
                            std::fabs(Geo::AngleDiff(a->Track, Geo::BearingDeg(home->Ll(), p))) < 45;
            // After a restart the aircraft has no history here, and mid-flight it can point at a
            // town on the way rather than the mine (PAG 4310 climbing out of Sudbury flies straight at
            // Timmins). Today's saved path says where this leg started and that it's coming here:
            // pick it back up if the aircraft is where that path left off, still heading in.
            std::string resumeKey;
            const Config::Airport* resumeFrom = nullptr;
            if (!inbound && !outbound && dHome > 45 && !LandingElsewhere(*m_Settings, *a))
            {
                std::string prefixKey = "auto|" + a->Callsign + "|" + DateKey(today) + "|in";
                for (const auto& kv : m_DayTracks)
                {
                    const TrackLog& t = kv.second;
                    if (kv.first.rfind(prefixKey, 0) != 0 || m_States.count(kv.first) || t.Pts.empty() || t.To != home->Code)
                        continue;
                    Geo::LL last = t.Pts.back();
                    if (Geo::DistNm(last, p) < 40 && dHome <= Geo::DistNm(last, home->Ll()) + 10)
                    {
                        resumeKey = kv.first;
                        resumeFrom = m_Settings->FindAirport(t.From);
                    }
                }
                if (!resumeKey.empty())
                    inbound = true;
            }
            if (!inbound && !outbound)
                continue;

            const Config::Airport* other = resumeFrom;
            double best = 1e9;
            for (const auto& ap : m_Settings->Airports)
            {
                if (resumeFrom)
                    break;
                if (!ap.HasCoords || ap.Code == home->Code)
                    continue;
                if (inbound)
                {
                    double d = Geo::DistNm(p, ap.Ll());
                    double behind = std::fabs(Geo::AngleDiff(Geo::BearingDeg(p, ap.Ll()), a->Track + 180));
                    double score = d < 12 ? d : (behind < 25 ? 100 + d : (Geo::DistNm(first, ap.Ll()) < 30 ? 1000 + d : 1e9));
                    if (score < best)
                    {
                        best = score;
                        other = &ap;
                    }
                }
                else
                {
                    double off = std::fabs(Geo::AngleDiff(Geo::BearingDeg(home->Ll(), ap.Ll()), a->Track));
                    if (off < 20 && off < best)
                    {
                        best = off;
                        other = &ap;
                    }
                }
            }
            if (!other && outbound)
                continue; // can't name where it's going
            if (!other)
            {
                m_ExtraAirports.push_back(Config::Airport());
                Config::Airport& x = m_ExtraAirports.back();
                x.Code = "";
                x.City = L"—";
                x.Name = L"First seen in flight";
                x.Lat = first.Lat;
                x.Lon = first.Lon;
                x.ShowOnMap = false;
                other = &x;
            }

            // Same callsign again today (a later leg): number it rather than skip it.
            std::string key = "auto|" + a->Callsign + "|" + DateKey(today) + (inbound ? "|in" : "|out");
            if (!resumeKey.empty())
                key = resumeKey; // carry on the same path
            // (a new leg also skips paths saved earlier today, so two legs never share one line)
            auto taken = [&](const std::string& k)
            { return m_States.count(k) || (k != resumeKey && m_DayTracks.count(k)); };
            for (int leg = 2; taken(key) && leg < 10; ++leg)
                key = "auto|" + a->Callsign + "|" + DateKey(today) + (inbound ? "|in" : "|out") + std::to_string(leg);
            if (m_States.count(key))
                continue;
            FlightState& s = m_States[key];
            s.Key = key;
            s.IsAuto = true;
            s.Date = today;
            s.Def.Flight = Narrow(FormatIdent(a->Callsign));
            s.Def.Callsign = a->Callsign;
            s.Def.Registration = a->Reg;
            s.Def.Aircraft = AircraftName(a->Type);
            s.From = inbound ? other : home;
            s.To = inbound ? home : other;
            s.Def.From = s.From->Code;
            s.Def.To = s.To->Code;
            double gs = std::max(a->Gs, 120.0);
            s.SchedDep = a->Trail.empty() ? now : a->Trail.front().T;
            s.SchedArr = s.SchedDep + Geo::DistNm(s.From->Ll(), s.To->Ll()) / gs * 3600.0 + m_Settings->ApproachPadMin * 60.0;
            s.EstDep = s.SchedDep;
            s.EstArr = s.SchedArr;
            ApplyFix(s, *a, now);
            usedHex.insert(a->Hex);
            Log(L"picked up %S (%s -> %s) from ADS-B", a->Callsign.c_str(), s.From->City.c_str(), s.To->City.c_str());
            Emit([&]
                 { return FormatIdent(a->Callsign) +
                          (inbound ? Lang::T(L" from ", L" de ") + City(s.From) + Lang::T(L" is on its way in", L" est en route vers ici")
                                   : Lang::T(L" to ", L" vers ") + City(s.To) + Lang::T(L" has departed", L" a décollé")); }, Tone::Info, inbound ? EventKind::PickedUp : EventKind::Departed);
        }
    }

    // ====================================================================== update

    void Tracker::Update(double now, const std::vector<Aircraft>& traffic, bool feedHealthy)
    {
        if (!m_Settings)
            return;
        m_FeedHealthy = feedHealthy;
        Instantiate(now);

        std::vector<const Aircraft*> live;
        for (const auto& a : traffic)
            if (a.HasPos && now - a.PosTime < 600)
                live.push_back(&a);

        struct Pair
        {
            double Score;
            FlightState* S;
            const Aircraft* A;
            bool Id;
        };
        std::vector<Pair> pairs;
        for (auto& kv : m_States)
        {
            FlightState& s = kv.second;
            if (!s.Geo())
                continue;
            if (s.Phase == Phase::Landed || s.Phase == Phase::Cancelled)
                continue;
            if (now < s.SchedDep - 4 * 3600)
                continue;
            bool hasIds = s.HasIds();
            std::string reg = NormalizeReg(s.Def.Registration);
            std::string cs = NormalizeReg(s.Def.Callsign);
            for (const Aircraft* a : live)
            {
                bool idMatch = hasIds && ((!cs.empty() && a->Callsign == cs) || (!reg.empty() && NormalizeReg(a->Reg) == reg) ||
                                          (!s.Def.Hex.empty() && a->Hex == s.Def.Hex));
                bool autoCand = !hasIds && m_Settings->AutoMatch;
                if (!idMatch && !autoCand)
                    continue;
                double sc = 0;
                if (!Consistent(s, *a, now, idMatch, sc))
                    continue;
                if (s.Hex == a->Hex)
                    sc -= 50; // stick with the aircraft we already have
                pairs.push_back({sc, &s, a, idMatch});
            }
        }
        std::sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y)
                  { return x.Score < y.Score; });
        std::unordered_set<std::string> usedHex;
        std::unordered_map<FlightState*, const Aircraft*> assigned;
        for (const auto& p : pairs)
        {
            if (usedHex.count(p.A->Hex) || assigned.count(p.S))
                continue;
            usedHex.insert(p.A->Hex);
            assigned[p.S] = p.A;
            p.S->AutoMatched = !p.Id;
        }

        // A route-paired aircraft that is still clearly visible but no longer fits the flight was
        // the wrong aircraft: drop it and go back to the schedule instead of treating it as lost.
        for (auto& kv : m_States)
        {
            FlightState& s = kv.second;
            if (!s.AutoMatched || s.Hex.empty() || assigned.count(&s))
                continue;
            if (s.Phase != Phase::Airborne && s.Phase != Phase::Approach)
                continue;
            bool stillVisible = false;
            for (const Aircraft* a : live)
                if (a->Hex == s.Hex && now - a->PosTime < 75)
                    stillVisible = true;
            if (!stillVisible)
                continue;
            Log(L"%s: dropped route match %S (aircraft left the route)", Widen(s.Def.Flight).c_str(), s.Hex.c_str());
            s.Phase = Phase::Scheduled;
            s.Hex.clear();
            s.AutoMatched = false;
            s.HasFix = false;
            s.SignalLost = false;
            s.Eta = 0;
            s.ActualDep = 0;
            s.Progress = -1;
        }

        // A flight picked up as coming here that is now landing somewhere else (a stop, a
        // diversion): it isn't coming here on this leg. Take it off; the next leg is picked up
        // when it leaves.
        for (auto it = m_States.begin(); it != m_States.end();)
        {
            FlightState& s = it->second;
            auto as = assigned.find(&s);
            const Config::Airport* stop = nullptr;
            if (s.IsAuto && s.To == m_Settings->Home() && s.Phase != Phase::Landed && s.Phase != Phase::Cancelled &&
                as != assigned.end())
                stop = LandingElsewhere(*m_Settings, *as->second);
            if (!stop)
            {
                ++it;
                continue;
            }
            Log(L"%s: landing in %s, not here - taken off", Widen(s.Def.Flight).c_str(), stop->City.c_str());
            std::wstring flight = Widen(s.Def.Flight);
            const Config::Airport* ap = stop;
            Emit([&]
                 { return flight + Lang::T(L" is landing in ", L" atterrit à ") + City(ap) + Lang::T(L" first", L" d’abord"); }, Tone::Info, EventKind::Info);
            usedHex.erase(as->second->Hex);
            m_DayTracks.erase(it->first);
            it = m_States.erase(it);
        }

        std::unordered_map<std::string, Phase> before;
        for (auto& kv : m_States)
            before[kv.first] = kv.second.Phase;

        for (auto& kv : m_States)
        {
            FlightState& s = kv.second;
            if (!s.From || !s.To)
                continue;
            auto it = assigned.find(&s);
            if (it != assigned.end())
            {
                const Aircraft& a = *it->second;
                if (now - a.PosTime > 75 && s.HasFix && s.Hex == a.Hex)
                    NoFix(s, now);
                else
                    ApplyFix(s, a, now);
            }
            else
            {
                NoFix(s, now);
            }
        }
        AutoPickup(now, live, usedHex);

        // Arrivals first so departures can wait on their inbound aircraft.
        for (int pass = 0; pass < 2; ++pass)
            for (auto& kv : m_States)
            {
                FlightState& s = kv.second;
                if (!s.From || !s.To)
                    continue;
                bool dependent = InboundOf(s) != nullptr;
                if ((pass == 0) == !dependent)
                    Estimate(s, now, feedHealthy);
            }

        for (auto& kv : m_States)
        {
            auto b = before.find(kv.first);
            if (b == before.end())
                continue; // brand-new (announced by AutoPickup if relevant)
            Announce(kv.second, b->second, now);
            bool done = kv.second.Phase == Phase::Landed || kv.second.Phase == Phase::Cancelled;
            if (m_OnCompleted && done && b->second != kv.second.Phase)
                m_OnCompleted(kv.second);
        }
        m_EventsArmed = true;
    }

    void Tracker::Announce(FlightState& s, Phase was, double now)
    {
        const Config::Airport* home = m_Settings->Home();
        if (!s.From || !s.To || !home)
            return;
        bool arrival = s.To == home, departure = s.From == home;
        if (!arrival && !departure)
            return;
        std::wstring name = Widen(s.Def.Flight);
        double sched = arrival ? s.SchedArr : s.SchedDep;
        double est = arrival ? s.EstArr : s.EstDep;
        int delay = (int)std::lround((est - sched) / 60.0);

        if (!m_EventsArmed)
        {
            // First pass after start: take the current state as the baseline, announce only changes.
            s.AnnouncedDelay = std::max(0, delay);
            return;
        }
        if (was != s.Phase)
        {
            if (s.Phase == Phase::Airborne && was == Phase::Scheduled)
            {
                if (arrival)
                    Emit([&]
                         { return name + Lang::T(L" departed ", L" a décollé de ") + City(s.From) + Lang::T(L"  ·  lands about ", L"  ·  atterrit vers ") +
                                  FormatHHMM(s.EstArr); }, Tone::Info, EventKind::Departed);
                else
                    Emit([&]
                         { return name + Lang::T(L" to ", L" vers ") + City(s.To) + Lang::T(L" has departed", L" a décollé"); }, Tone::Info, EventKind::Departed);
            }
            else if (s.Phase == Phase::Approach && was == Phase::Airborne && arrival)
            {
                Emit([&]
                     { return name + Lang::T(L" from ", L" de ") + City(s.From) + Lang::T(L" is on final approach", L" est en approche finale"); }, Tone::Good, EventKind::Approach);
            }
            else if (s.Phase == Phase::Landed && arrival)
            {
                const FlightState* out = OutboundOf(s);
                Emit([&]
                     {
                std::wstring text = name + Lang::T(L" from ", L" de ") + City(s.From) +
                                    (s.ArrivalEstimated ? Lang::T(L" has arrived", L" est arrivé") : Lang::T(L" has landed", L" a atterri"));
                if (out)
                    text += Lang::T(L"  ·  next departure ", L"  ·  prochain départ ") + Widen(out->Def.Flight) + Lang::T(L" at ", L" à ") +
                            FormatHHMM(out->EstDep);
                return text; }, Tone::Good, EventKind::Landed);
            }
            else if (s.Phase == Phase::Cancelled)
            {
                Emit([&]
                     { return name + (arrival ? Lang::T(L" from ", L" de ") + City(s.From) : Lang::T(L" to ", L" vers ") + City(s.To)) +
                              Lang::T(L" is cancelled", L" est annulé"); }, Tone::Bad, EventKind::Cancelled);
            }
        }
        bool active = s.Phase != Phase::Landed && s.Phase != Phase::Cancelled && !s.NoUpdate && !s.IsAuto;
        if (active && !(departure && s.Phase != Phase::Scheduled))
        {
            if (delay >= 10 && delay - s.AnnouncedDelay >= 10)
            {
                Emit([&]
                     { return name + Lang::T(L" now expected ", L" maintenant prévu à ") + FormatHHMM(est) + L"  ·  " +
                              std::to_wstring(delay) + Lang::T(L" min late", L" min de retard"); }, Tone::Warn, EventKind::Delayed);
                s.AnnouncedDelay = delay;
            }
            else if (s.AnnouncedDelay >= 10 && delay <= m_Settings->OnTimeToleranceMin)
            {
                Emit([&]
                     { return name + Lang::T(L" is back on time", L" est de nouveau à l'heure"); }, Tone::Good, EventKind::OnTime);
                s.AnnouncedDelay = 0;
            }
        }
    }

    // ====================================================================== board rows

    Tone Tracker::PunctualityTone(double delayMin) const
    {
        if (delayMin > m_Settings->OnTimeToleranceMin)
            return Tone::Warn;
        if (delayMin < -m_Settings->OnTimeToleranceMin)
            return Tone::Early;
        return Tone::Good;
    }

    std::wstring Tracker::DeltaText(double delayMin) const
    {
        int m = (int)std::lround(delayMin);
        if (std::fabs(delayMin) <= m_Settings->OnTimeToleranceMin)
            return Lang::T(L"ON TIME", L"À L'HEURE");
        wchar_t buf[48];
        int am = std::abs(m);
        if (Lang::Fr())
        {
            // "RETARD 20 MIN" / "AVANCE 1 H 05"
            if (am >= 60)
                swprintf_s(buf, L"%s %d H %02d", m > 0 ? L"RETARD" : L"AVANCE", am / 60, am % 60);
            else
                swprintf_s(buf, L"%s %d MIN", m > 0 ? L"RETARD" : L"AVANCE", am);
        }
        else
        {
            if (am >= 60)
                swprintf_s(buf, L"%dH %02dM %s", am / 60, am % 60, m > 0 ? L"LATE" : L"EARLY");
            else
                swprintf_s(buf, L"%d MIN %s", am, m > 0 ? L"LATE" : L"EARLY");
        }
        return buf;
    }

    BoardRow Tracker::MakeRow(const FlightState& s, double now, bool departure) const
    {
        BoardRow r;
        r.Key = s.Key;
        r.Flight = Widen(s.Def.Flight);
        r.Sub = s.Def.Aircraft;
        if (!s.Def.Registration.empty())
            r.Sub += (r.Sub.empty() ? L"" : L"  ·  ") + Widen(s.Def.Registration);
        if (r.Sub.empty())
            r.Sub = s.Def.Op;
        const Config::Airport* other = departure ? s.To : s.From;
        r.Place = other ? other->City : Widen(departure ? s.Def.To : s.Def.From);
        r.PlaceSub = other ? other->Name + (other->Code.empty() ? L"" : L"  ·  " + Widen(other->Code)) : L"";
        if (!s.Def.Route.empty())
        {
            // Multi-stop departures show the whole trip in the big line ("NORTH BAY → TORONTO").
            if (departure)
            {
                r.Place = Lang::Upper(s.Def.Route);
            }
            else
            {
                r.PlaceSub = s.Def.Route;
            }
        }
        r.Live = s.HasFix && !s.SignalLost && !s.Hex.empty();

        // The people in the room are leaving: for a departure, say where its aircraft is; for an
        // arrival, say which departure it turns into.
        if (departure && s.Phase == Phase::Scheduled)
        {
            if (const FlightState* in = InboundOf(s))
            {
                switch (in->Phase)
                {
                    case Phase::Landed:
                        r.PlaceSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->Def.Flight) +
                                     (in->ArrivalEstimated ? Lang::T(L" has arrived", L" arrivé") : Lang::T(L" has landed", L" posé"));
                        r.PlaceSubTone = Tone::Good;
                        break;
                    case Phase::Airborne:
                    case Phase::Approach:
                        r.PlaceSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->Def.Flight) + Lang::T(L"  ·  lands ", L"  ·  atterrit ") +
                                     FormatHHMM(in->EstArr);
                        r.PlaceSubTone = Tone::Info;
                        break;
                    case Phase::Cancelled:
                        r.PlaceSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->Def.Flight) + Lang::T(L" cancelled", L" annulé");
                        r.PlaceSubTone = Tone::Bad;
                        break;
                    default:
                        r.PlaceSub = Lang::T(L"Inbound due ", L"Vol entrant prévu ") + FormatHHMM(in->EstArr);
                        r.PlaceSubTone = Tone::Muted;
                        break;
                }
            }
        }
        else if (!departure && s.Phase != Phase::Cancelled)
        {
            if (const FlightState* out = OutboundOf(s))
            {
                r.PlaceSub = Lang::T(L"Next departure ", L"Prochain départ ") + Widen(out->Def.Flight) + L"  ·  " + FormatHHMM(out->EstDep);
                r.PlaceSubTone = Tone::Neutral;
            }
        }

        double sched = departure ? s.SchedDep : s.SchedArr;
        double est = departure ? s.EstDep : s.EstArr;
        double delay = (est - sched) / 60.0;
        r.Sched = s.IsAuto ? L"—" : FormatHHMM(sched);
        r.Est = FormatHHMM(est);
        r.SortKey = (s.Phase == Phase::Cancelled) ? sched : est;
        bool trackable = (s.HasIds() || s.AutoMatched || s.HasProv) && (m_FeedHealthy || s.HasProv);
        const std::string& st = s.Def.Status;
        r.Done = s.Phase == Phase::Landed || s.Phase == Phase::Cancelled ||
                 (departure && (s.Phase == Phase::Airborne || s.Phase == Phase::Approach));

        if (s.Phase == Phase::Cancelled)
        {
            r.Status = Lang::T(L"CANCELLED", L"ANNULÉ");
            r.StatusTone = Tone::Bad;
            r.Est = L"—";
            r.EstTone = Tone::Muted;
            r.Delta = s.Def.Remark;
            r.DeltaTone = Tone::Muted;
            return r;
        }
        if (s.HasProv && s.Prov.Diverted)
        {
            r.Status = Lang::T(L"DIVERTED", L"DÉROUTÉ");
            r.StatusTone = Tone::Bad;
            r.EstTone = Tone::Muted;
            r.Delta = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
            r.DeltaTone = Tone::Muted;
            r.Done = true;
            return r;
        }

        r.EstTone = PunctualityTone(delay);
        r.Delta = DeltaText(delay);
        r.DeltaTone = r.EstTone;
        if (s.IsAuto)
        {
            r.EstTone = Tone::Info;
            r.Delta = Lang::T(L"NOT ON TODAY'S SCHEDULE", L"HORS HORAIRE AUJOURD'HUI");
            r.DeltaTone = Tone::Muted;
            r.Unscheduled = true;
        }

        if (s.NoUpdate)
        {
            r.Status = Lang::T(L"NO UPDATE", L"SANS INFO");
            r.StatusTone = Tone::Neutral;
            r.Est = L"—";
            r.EstTone = Tone::Muted;
            r.Delta = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
            r.DeltaTone = Tone::Muted;
            r.SortKey = sched;
            return r;
        }
        if (s.Phase == Phase::Landed && s.ArrivalTimeUnknown)
        {
            r.Status = Lang::T(L"ARRIVED", L"ARRIVÉ");
            r.StatusTone = Tone::Info;
            r.Est = L"—";
            r.EstTone = Tone::Muted;
            r.Delta = L"";
            r.Progress = departure ? 1.0 : -1.0;
            return r;
        }

        if (!departure)
        {
            switch (s.Phase)
            {
                case Phase::Landed:
                    r.Status = s.ArrivalEstimated ? Lang::T(L"ARRIVED", L"ARRIVÉ") : Lang::T(L"LANDED", L"ATTERRI");
                    r.StatusTone = Tone::Info;
                    break;
                case Phase::Approach:
                    r.Status = Lang::T(L"ARRIVING", L"EN APPROCHE");
                    r.StatusTone = s.IsAuto ? Tone::Info : r.EstTone;
                    r.Pulse = true;
                    r.Progress = s.Progress;
                    break;
                case Phase::Airborne:
                    r.Status = Lang::T(L"EN ROUTE", L"EN VOL");
                    r.StatusTone = s.IsAuto ? Tone::Info : r.EstTone;
                    r.Progress = s.Progress;
                    break;
                default:
                    if (st == "DELAYED" || delay > m_Settings->OnTimeToleranceMin)
                    {
                        r.Status = Lang::T(L"DELAYED", L"RETARDÉ");
                        r.StatusTone = Tone::Warn;
                    }
                    else if (trackable || st == "ON TIME")
                    {
                        r.Status = Lang::T(L"ON TIME", L"À L'HEURE");
                        r.StatusTone = Tone::Good;
                    }
                    else
                    {
                        r.Status = now > s.SchedDep ? Lang::T(L"EXPECTED", L"ATTENDU") : Lang::T(L"SCHEDULED", L"PRÉVU");
                        r.StatusTone = Tone::Neutral;
                        r.EstTone = Tone::Neutral;
                        r.Delta = L"";
                    }
                    break;
            }
        }
        else
        {
            switch (s.Phase)
            {
                case Phase::Airborne:
                case Phase::Approach:
                case Phase::Landed:
                    r.Status = s.Phase == Phase::Landed ? Lang::T(L"ARRIVED", L"ARRIVÉ") : Lang::T(L"DEPARTED", L"PARTI");
                    r.StatusTone = Tone::Info;
                    r.Progress = s.Phase == Phase::Landed ? 1.0 : s.Progress;
                    r.Delta = (s.Phase == Phase::Landed ? Lang::T(L"ARRIVED ", L"ARRIVÉ ") : Lang::T(L"ARRIVES ", L"ARRIVÉE ")) +
                              FormatHHMM(s.EstArr);
                    r.DeltaTone = Tone::Info;
                    break;
                default:
                {
                    const FlightState* in = InboundOf(s);
                    if (st == "DELAYED" || delay > m_Settings->OnTimeToleranceMin)
                    {
                        r.Status = Lang::T(L"DELAYED", L"RETARDÉ");
                        r.StatusTone = Tone::Warn; // the aircraft line under the city says why
                    }
                    else if (trackable || st == "ON TIME" ||
                             (in && (in->Phase == Phase::Airborne || in->Phase == Phase::Approach ||
                                     in->Phase == Phase::Landed || ((in->HasIds() || in->AutoMatched) && m_FeedHealthy))))
                    {
                        r.Status = Lang::T(L"ON TIME", L"À L'HEURE");
                        r.StatusTone = Tone::Good;
                    }
                    else
                    {
                        r.Status = Lang::T(L"SCHEDULED", L"PRÉVU");
                        r.StatusTone = Tone::Neutral;
                        r.EstTone = Tone::Neutral;
                        r.Delta = L"";
                    }
                    // What people in the lounge actually want: how long until they go.
                    double mins = (s.EstDep - now) / 60.0;
                    if (mins > 0.5 && mins < 180)
                    {
                        int m = (int)std::ceil(mins);
                        wchar_t cd[32];
                        if (m >= 60)
                            swprintf_s(cd, Lang::T(L"IN %dH %02dM", L"DANS %d H %02d"), m / 60, m % 60);
                        else
                            swprintf_s(cd, Lang::T(L"IN %d MIN", L"DANS %d MIN"), m);
                        r.Delta = r.Delta.empty() ? std::wstring(cd) : r.Delta + L"  ·  " + cd;
                    }
                    break;
                }
            }
        }
        if (!s.Def.Remark.empty() && r.Delta.empty())
        {
            r.Delta = s.Def.Remark;
            r.DeltaTone = Tone::Muted;
        }
        return r;
    }

    void Tracker::BuildNext(double now, NextFlight& n) const
    {
        n = NextFlight();
        const Config::Airport* home = m_Settings->Home();
        const FlightState* best = nullptr;
        for (const auto& kv : m_States)
        {
            const FlightState& s = kv.second;
            if (s.From != home || !s.To)
                continue;
            if (s.Phase != Phase::Scheduled)
                continue;
            if (now > s.EstDep + 3 * 3600)
                continue;
            if (!best || s.EstDep < best->EstDep)
                best = &s;
        }
        if (best)
        {
            BoardRow r = MakeRow(*best, now, true);
            n.Valid = true;
            n.Key = best->Key;
            n.Flight = r.Flight;
            n.Aircraft = best->Def.Aircraft;
            n.DestCity = r.Place;
            n.DestCode = best->Def.To;
            n.SchedDep = best->SchedDep;
            n.EstDep = best->EstDep;
            n.EstArr = best->EstArr;
            n.Status = r.Status;
            n.StatusTone = r.StatusTone;
            n.TimeTone = r.EstTone;
            n.Pulse = r.Pulse;
            double delay = (best->EstDep - best->SchedDep) / 60.0;
            double mins = (best->EstDep - now) / 60.0;
            std::wstring cd;
            if (best->NoUpdate)
            {
                cd = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
            }
            else if (mins > 0.5)
            {
                int m = (int)std::ceil(mins);
                wchar_t b[32];
                if (m >= 60)
                    swprintf_s(b, Lang::T(L"IN %dH %02dM", L"DANS %d H %02d"), m / 60, m % 60);
                else
                    swprintf_s(b, Lang::T(L"IN %d MIN", L"DANS %d MIN"), m);
                cd = b;
            }
            else
            {
                cd = Lang::T(L"DEPARTING NOW", L"DÉPART IMMINENT");
            }
            if (!best->NoUpdate && delay > m_Settings->OnTimeToleranceMin)
                cd = DeltaText(delay) + L"  ·  " + cd;
            n.Countdown = cd;
            n.CountdownTone = best->NoUpdate ? Tone::Muted : PunctualityTone(delay);

            if (const FlightState* in = InboundOf(*best))
            {
                n.AircraftKey = in->Key;
                n.AircraftFrom = in->From ? TitleCase(in->From->City) : L"";
                std::wstring fl = Widen(in->Def.Flight);
                switch (in->Phase)
                {
                    case Phase::Scheduled:
                        n.AircraftPhase = 1;
                        n.AircraftText = fl + Lang::T(L" leaves ", L" quitte ") + n.AircraftFrom + Lang::T(L" ", L" à ") +
                                         FormatHHMM(in->EstDep) + Lang::T(L"  ·  lands here ", L"  ·  atterrit ici ") +
                                         FormatHHMM(in->EstArr);
                        break;
                    case Phase::Airborne:
                    case Phase::Approach:
                    {
                        n.AircraftPhase = 2;
                        n.AircraftProgress = in->Progress;
                        std::wstring dist;
                        if (in->HasFix && in->Geo())
                        {
                            double age = std::max(0.0, now - in->LastPosTime);
                            double d = std::max(0.0, Geo::DistNm(in->LastPos, home->Ll()) -
                                                         std::max(in->LastGs, 90.0) * age / 3600.0);
                            dist = Lang::T(L"", L"à ") + std::to_wstring((int)std::lround(d)) + Lang::T(L" NM out  ·  ", L" NM  ·  ");
                        }
                        n.AircraftText = fl + Lang::T(L" from ", L" de ") + n.AircraftFrom + L"  ·  " + dist +
                                         Lang::T(L"lands ", L"atterrit ") + FormatHHMM(in->EstArr);
                        break;
                    }
                    case Phase::Landed:
                        n.AircraftPhase = 3;
                        n.AircraftText = in->ArrivalTimeUnknown
                                             ? std::wstring(Lang::T(L"On the ground here", L"Au sol ici"))
                                             : fl + (in->ArrivalEstimated ? Lang::T(L" arrived about ", L" arrivé vers ") : Lang::T(L" landed ", L" a atterri à ")) +
                                                   FormatHHMM(in->ActualArr) + Lang::T(L"  ·  on the ground here", L"  ·  au sol ici");
                        break;
                    case Phase::Cancelled:
                        n.AircraftPhase = 4;
                        n.AircraftText = fl + Lang::T(L" from ", L" de ") + n.AircraftFrom +
                                         Lang::T(L" is cancelled  ·  check with dispatch", L" est annulé  ·  voir la répartition");
                        break;
                }
            }
            return;
        }

        // Nothing left today: the next operating day.
        LocalDate today = LocalDateOf(now);
        for (int off = 1; off <= 7; ++off)
        {
            LocalDate d = AddDays(today, off);
            std::string ds = DateString(d);
            const Config::ScheduledFlight* f = nullptr;
            double t = 0;
            for (const auto& c : m_Sched.Flights)
            {
                if (c.From != home->Code || c.Status == "CANCELLED")
                    continue;
                if (!c.Date.empty() ? c.Date != ds
                                    : (!c.Days.empty() && std::find(c.Days.begin(), c.Days.end(), d.Wday) == c.Days.end()))
                    continue;
                double ct = LocalEpoch(d, c.DepMin);
                if (!f || ct < t)
                {
                    f = &c;
                    t = ct;
                }
            }
            if (!f)
                continue;
            const Config::Airport* to = m_Settings->FindAirport(f->To);
            n.Valid = true;
            n.LaterDay = true;
            n.Key = "later|" + f->Flight;
            n.Flight = Widen(f->Flight);
            n.Aircraft = f->Aircraft;
            n.DestCode = f->To;
            if (!f->Route.empty())
            {
                n.DestCity = Lang::Upper(f->Route);
            }
            else
            {
                n.DestCity = to ? to->City : Widen(f->To);
            }
            n.DayLabel = off == 1 ? Lang::T(L"TOMORROW", L"DEMAIN") : Lang::Day(d.Wday);
            n.SchedDep = n.EstDep = t;
            n.EstArr = LocalEpoch(d, f->ArrMin);
            n.Status = Lang::T(L"SCHEDULED", L"PRÉVU");
            n.StatusTone = Tone::Neutral;
            n.TimeTone = Tone::Neutral;
            n.Countdown = n.DayLabel;
            n.CountdownTone = Tone::Neutral;
            return;
        }
    }

    void Tracker::Build(double now, const std::vector<Aircraft>& traffic, ViewModel& vm) const
    {
        vm = ViewModel(); // every list is rebuilt from scratch (overhead and upcoming used to pile up)
        vm.Notice = m_Sched.Notice;
        if (!m_Settings)
            return;
        const Config::Airport* home = m_Settings->Home();
        if (!home)
            return;

        std::unordered_map<std::string, const Aircraft*> byHex;
        for (const auto& a : traffic)
            byHex[a.Hex] = &a;
        std::unordered_set<std::string> trackedHex;

        BuildNext(now, vm.Next);
        BuildTracks(now, vm);
        vm.Night = false;

        for (const auto& kv : m_States)
        {
            const FlightState& s = kv.second;
            if (!s.From || !s.To)
                continue;
            bool arrival = s.To == home, departure = s.From == home;

            if (arrival)
            {
                bool show = true;
                if (s.Phase == Phase::Landed)
                    show = now - s.ActualArr < m_Settings->LandedHoldMin * 60;
                else if (s.Phase == Phase::Cancelled)
                    show = now < s.SchedArr + 2 * 3600;
                else if (s.Phase == Phase::Scheduled)
                    show = now < s.EstArr + 3 * 3600;
                if (show)
                    vm.Arrivals.push_back(MakeRow(s, now, false));
            }
            if (departure)
            {
                bool show = true;
                if (s.Phase == Phase::Airborne || s.Phase == Phase::Approach || s.Phase == Phase::Landed)
                    show = now - s.EstDep < m_Settings->DepartedHoldMin * 60;
                else if (s.Phase == Phase::Cancelled)
                    show = now < s.SchedDep + 2 * 3600;
                else
                    show = now < s.EstDep + 3 * 3600;
                if (show)
                    vm.Departures.push_back(MakeRow(s, now, true));
            }

            // ---- map aircraft
            if ((s.Phase != Phase::Airborne && s.Phase != Phase::Approach) || !s.Geo())
                continue;
            MapPlane p;
            p.Key = s.Key;
            p.Tracked = true;
            p.Label = Widen(s.Def.Flight);
            p.HasDest = true;
            p.Dest = s.To->Ll();
            double delay = (s.EstArr - s.SchedArr) / 60.0;
            p.Tone = s.IsAuto ? (s.To == home ? Tone::Accent : Tone::Info) : PunctualityTone(delay);
            auto it = s.Hex.empty() ? byHex.end() : byHex.find(s.Hex);
            if (it != byHex.end() && !s.SignalLost)
            {
                const Aircraft& a = *it->second;
                p.Hex = a.Hex;
                p.Pos = PredictPosition(a, now);
                p.Track = a.Track;
                p.Line2 = (a.HasAlt ? FormatAltitude(a.AltFt) : std::wstring(L"ALT —")) +
                          (a.HasGs ? L"  ·  " + std::to_wstring((int)std::lround(a.Gs)) + L" KT" : L"");
                trackedHex.insert(a.Hex);
            }
            else if (s.HasFix)
            {
                double age = now - s.LastPosTime;
                double dLast = Geo::DistNm(s.LastPos, s.To->Ll());
                double moved = std::min(dLast, std::max(s.LastGs, 90.0) * age / 3600.0);
                p.Pos = dLast > 0.1 ? Geo::Intermediate(s.LastPos, s.To->Ll(), moved / dLast) : s.LastPos;
                p.Track = Geo::BearingDeg(p.Pos, s.To->Ll());
                p.Estimated = true;
                p.Line2 = Lang::T(L"BELOW RADAR COVERAGE · EST.", L"HORS COUVERTURE RADAR · EST.");
                if (!s.Hex.empty())
                    trackedHex.insert(s.Hex);
            }
            else
            {
                p.Pos = Geo::Intermediate(s.From->Ll(), s.To->Ll(), std::clamp(s.Progress, 0.0, 1.0));
                p.Track = Geo::BearingDeg(p.Pos, s.To->Ll());
                p.Estimated = true;
                p.Line2 = Lang::T(L"NOT TRACKED · EST. POSITION", L"NON SUIVI · POSITION EST.");
            }
            double mins = (s.EstArr - now) / 60.0;
            if (mins < 1.0)
                p.Line3 = Lang::T(L"LANDING NOW", L"ATTERRISSAGE");
            else
                p.Line3 = Lang::T(L"ETA ", L"ARRIVÉE ") + FormatHHMM(s.EstArr) + L"  ·  " + std::to_wstring((int)std::ceil(mins)) + L" MIN";
            vm.Planes.push_back(p);
        }

        // ---- unscheduled aircraft near home + background traffic
        for (const auto& a : traffic)
        {
            if (!a.HasPos || trackedHex.count(a.Hex))
                continue;
            if (now - a.PosTime > 180)
                continue;
            Geo::LL pos = PredictPosition(a, now);
            double dHome = Geo::DistNm(pos, home->Ll());
            bool ground = OnGroundNear(a, home);
            bool approaching = !ground && a.HasTrack &&
                               std::fabs(Geo::AngleDiff(a.Track, Geo::BearingDeg(pos, home->Ll()))) < 60;
            if (m_Settings->AutoDetect && !ground && approaching && dHome < m_Settings->AutoDetectNm &&
                (!a.HasAlt || a.AltFt < m_Settings->AutoDetectMaxAltFt))
            {
                double gs = (a.HasGs && a.Gs > 60) ? a.Gs : 150.0;
                double eta = a.PosTime + dHome / gs * 3600.0 + 120;
                BoardRow r;
                r.Key = "adsb|" + a.Hex;
                r.Flight = !a.Callsign.empty() ? FormatIdent(a.Callsign) : Widen(!a.Reg.empty() ? a.Reg : ToUpperAscii(a.Hex));
                r.Sub = AircraftName(a.Type);
                if (!a.Reg.empty() && !a.Callsign.empty())
                    r.Sub += (r.Sub.empty() ? L"" : L"  ·  ") + Widen(a.Reg);
                r.Place = Lang::T(L"UNSCHEDULED", L"NON PRÉVU");
                r.PlaceSub = Lang::T(L"Detected near ", L"Détecté près de ") + home->Name;
                r.Sched = L"—";
                r.Est = FormatHHMM(eta);
                r.EstTone = Tone::Info;
                r.Status = Lang::T(L"ARRIVING", L"EN APPROCHE");
                r.StatusTone = Tone::Info;
                r.Pulse = true;
                r.Live = true;
                r.Unscheduled = true;
                r.SortKey = eta;
                vm.Arrivals.push_back(r);

                MapPlane p;
                p.Key = r.Key;
                p.Hex = a.Hex;
                p.Pos = pos;
                p.Track = a.Track;
                p.Tracked = true;
                p.Tone = m_Sched.Flights.empty() ? Tone::Accent : Tone::Info;
                p.Label = r.Flight;
                p.Line2 = (a.HasAlt ? FormatAltitude(a.AltFt) : std::wstring(L"ALT —")) +
                          (a.HasGs ? L"  ·  " + std::to_wstring((int)std::lround(a.Gs)) + L" KT" : L"");
                p.Line3 = Lang::T(L"ETA ", L"ARRIVÉE ") + FormatHHMM(eta);
                p.HasDest = true;
                p.Dest = home->Ll();
                vm.Planes.push_back(p);
                continue;
            }
            if (m_Settings->ShowOtherTraffic && dHome < m_Settings->OtherTrafficNm)
            {
                MapPlane p;
                p.Key = "bg|" + a.Hex;
                p.Hex = a.Hex;
                p.Pos = pos;
                p.Track = a.Track;
                p.OnGround = ground;
                p.Tone = Tone::Muted;
                vm.Planes.push_back(p);
            }
        }

        // ---- departures on the coming days (fills the board on quiet days)
        {
            LocalDate today = LocalDateOf(now);
            for (int off = 1; off <= 7 && vm.Upcoming.size() < 8; ++off)
            {
                LocalDate d = AddDays(today, off);
                std::string ds = DateString(d);
                std::vector<std::pair<double, const Config::ScheduledFlight*>> dayList;
                for (const auto& f : m_Sched.Flights)
                {
                    if (f.From != home->Code || f.Status == "CANCELLED")
                        continue;
                    if (!f.Date.empty() ? f.Date != ds
                                        : (!f.Days.empty() && std::find(f.Days.begin(), f.Days.end(), d.Wday) == f.Days.end()))
                        continue;
                    dayList.push_back({LocalEpoch(d, f.DepMin), &f});
                }
                std::sort(dayList.begin(), dayList.end(), [](const auto& x, const auto& y)
                          { return x.first < y.first; });
                for (const auto& [t, f] : dayList)
                {
                    if (vm.Next.LaterDay && Widen(f->Flight) == vm.Next.Flight && t == vm.Next.EstDep)
                        continue; // in the card
                    const Config::Airport* to = m_Settings->FindAirport(f->To);
                    std::wstring dest = !f->Route.empty() ? f->Route : (to ? TitleCase(to->City) : Widen(f->To));
                    vm.Upcoming.push_back({off == 1 ? Lang::T(L"TOMORROW", L"DEMAIN") : Lang::Day(d.Wday), Widen(f->Flight), dest, t});
                    if (vm.Upcoming.size() >= 8)
                        break;
                }
            }
        }

        // ---- airliners passing overhead (the "something cool" when the board is quiet)
        if (m_Settings->ShowOtherTraffic)
            for (const auto& a : traffic)
            {
                if (!a.HasPos || trackedHex.count(a.Hex) || a.Callsign.empty() || a.OnGround)
                    continue;
                if (!a.HasAlt || a.AltFt < 8000 || now - a.PosTime > 120)
                    continue;
                Geo::LL pos = PredictPosition(a, now);
                double d = Geo::DistNm(home->Ll(), pos);
                if (d > m_Settings->OverheadNm)
                    continue;
                OverheadItem it;
                it.Hex = a.Hex;
                it.Callsign = a.Callsign;
                it.Type = AircraftName(a.Type);
                it.AltFt = a.AltFt;
                it.DistNm = d;
                it.Dir = Lang::Compass8((int)std::floor((Geo::BearingDeg(home->Ll(), pos) + 22.5) / 45.0));
                vm.Overhead.push_back(it);
            }
        std::sort(vm.Overhead.begin(), vm.Overhead.end(),
                  [](const OverheadItem& x, const OverheadItem& y)
                  { return x.DistNm < y.DistNm; });
        if (vm.Overhead.size() > 8)
            vm.Overhead.resize(8);

        // ---- night screen: only the clock and the schedule decide - nobody switches it.
        // Quiet when no departure is due within wakeBeforeMin, nothing in or out of home is in the
        // air, nothing landed or left in the last nightAfterLastMin, and no unknown aircraft is
        // heading in.
        if (m_Settings->NightEnabled)
        {
            double after = m_Settings->NightAfterLastMin * 60.0;
            bool busy = false;
            for (const auto& kv : m_States)
            {
                const FlightState& s = kv.second;
                if (!s.From || !s.To || (s.From != home && s.To != home))
                    continue;
                if (s.Phase == Phase::Airborne || s.Phase == Phase::Approach)
                    busy = true;
                if (s.Phase == Phase::Landed && s.To == home && now - s.ActualArr < after)
                    busy = true;
                if ((s.Phase == Phase::Airborne || s.Phase == Phase::Approach || s.Phase == Phase::Landed) &&
                    s.From == home && now - std::max(s.ActualDep, s.EstDep) < after)
                    busy = true;
            }
            for (const auto& r : vm.Arrivals)
                if (r.Unscheduled)
                    busy = true;
            bool soon = vm.Next.Valid && vm.Next.EstDep - now < m_Settings->NightWakeBeforeMin * 60.0;
            // Without a schedule nothing says when the next flight is, so night is also bounded by
            // the clock: only between nightFrom and nightTo.
            LocalDate ld = LocalDateOf(now);
            int mins = (int)std::floor((now - LocalEpoch(ld, 0)) / 60.0);
            bool nightHours = m_Settings->NightFromMin > m_Settings->NightToMin ? (mins >= m_Settings->NightFromMin || mins < m_Settings->NightToMin)
                                                                                : (mins >= m_Settings->NightFromMin && mins < m_Settings->NightToMin);
            vm.Night = !busy && !soon && (nightHours || vm.Next.Valid);
        }

        // ---- what's coming to the mine right now, soonest first (live, schedule or not)
        for (const auto& kv : m_States)
        {
            const FlightState& s = kv.second;
            if (s.To != home || !s.From)
                continue;
            bool flying = s.Phase == Phase::Airborne || s.Phase == Phase::Approach;
            bool justIn = s.Phase == Phase::Landed && s.ActualArr > 0 && now - s.ActualArr < 10 * 60;
            if (!flying && !justIn)
                continue;
            InboundInfo f;
            f.Key = s.Key;
            f.Flight = Widen(s.Def.Flight);
            f.Aircraft = s.Def.Aircraft;
            f.FromCity = s.From->City;
            f.FromCode = s.From->Code;
            f.Eta = flying ? s.EstArr : s.ActualArr;
            f.Left = s.ActualDep > 0 ? s.ActualDep : s.SchedDep;
            f.Estimated = flying ? (s.SignalLost || !s.HasFix) : s.ArrivalEstimated;
            f.Stage = !flying ? 3 : f.Estimated              ? 2
                                : s.Phase == Phase::Approach ? 1
                                                             : 0;
            f.Progress = flying ? s.Progress : 1.0;
            if (flying && s.HasFix)
            {
                double age = std::max(0.0, now - s.LastPosTime);
                f.LastSeen = s.LastPosTime;
                f.AltFt = s.LastAlt;
                f.GsKt = s.LastGs;
                f.DistNm = std::max(0.0, Geo::DistNm(s.LastPos, home->Ll()) - (f.Estimated ? std::max(s.LastGs, 90.0) * age / 3600.0 : 0.0));
            }
            vm.Inbound.push_back(f);
        }
        std::sort(vm.Inbound.begin(), vm.Inbound.end(), [](const InboundInfo& a, const InboundInfo& b)
                  {
        if ((a.Stage == 3) != (b.Stage == 3)) return a.Stage != 3;  // still flying first
        return a.Eta < b.Eta; });

        // ---- what actually came and went today, newest first
        {
            LocalDate today = LocalDateOf(now);
            for (const auto& kv : m_States)
            {
                const FlightState& s = kv.second;
                if (!s.From || !s.To || s.Date.Key() != today.Key())
                    continue;
                if (s.To == home && s.Phase == Phase::Landed && s.ActualArr > 0)
                    vm.Today.push_back({true, Widen(s.Def.Flight), TitleCase(s.From->City), s.ActualArr, s.ArrivalEstimated});
                if (s.From == home && (s.Phase == Phase::Airborne || s.Phase == Phase::Approach || s.Phase == Phase::Landed))
                {
                    double t = s.ActualDep > 0 ? s.ActualDep : s.SchedDep;
                    if (t > 0)
                        vm.Today.push_back({false, Widen(s.Def.Flight), TitleCase(s.To->City), t, s.IsAuto});
                }
            }
            std::sort(vm.Today.begin(), vm.Today.end(), [](const TodayItem& a, const TodayItem& b)
                      { return a.Time > b.Time; });
        }
        vm.HasSchedule = !m_Sched.Flights.empty();

        auto byKey = [](const BoardRow& x, const BoardRow& y)
        { return x.SortKey < y.SortKey; };
        std::stable_sort(vm.Arrivals.begin(), vm.Arrivals.end(), byKey);
        std::stable_sort(vm.Departures.begin(), vm.Departures.end(), byKey);

        // Empty section: say when the next one is instead of leaving a blank board.
        auto nextOf = [&](bool arrival) -> std::wstring
        {
            LocalDate today = LocalDateOf(now);
            for (int off = 0; off <= 7; ++off)
            {
                LocalDate d = AddDays(today, off);
                std::string ds = DateString(d);
                const Config::ScheduledFlight* best = nullptr;
                double bestT = 0;
                for (const auto& f : m_Sched.Flights)
                {
                    if ((arrival ? f.To : f.From) != home->Code || f.Status == "CANCELLED")
                        continue;
                    if (!f.Date.empty() ? f.Date != ds
                                        : (!f.Days.empty() && std::find(f.Days.begin(), f.Days.end(), d.Wday) == f.Days.end()))
                        continue;
                    double t = LocalEpoch(d, arrival ? f.ArrMin : f.DepMin);
                    if (t <= now)
                        continue;
                    if (!best || t < bestT)
                    {
                        best = &f;
                        bestT = t;
                    }
                }
                if (best)
                {
                    const Config::Airport* other = m_Settings->FindAirport(arrival ? best->From : best->To);
                    std::wstring place = other ? TitleCase(other->City) : Widen(arrival ? best->From : best->To);
                    std::wstring when = off == 0     ? std::wstring(Lang::T(L"later today", L"plus tard aujourd'hui"))
                                        : off == 1   ? std::wstring(Lang::T(L"tomorrow", L"demain"))
                                        : Lang::Fr() ? Lang::Lower(Lang::Day(d.Wday))
                                                     : TitleCase(Lang::Day(d.Wday));
                    return Lang::T(L"Next: ", L"Prochain : ") + Widen(best->Flight) +
                           (arrival ? Lang::T(L" from ", L" de ") : Lang::T(L" to ", L" vers ")) + place + L"  ·  " + when + L" " +
                           FormatHHMM(bestT);
                }
            }
            return L"";
        };
        if (vm.Arrivals.empty())
            vm.NextArrival = nextOf(true);
        if (vm.Departures.empty())
            vm.NextDeparture = nextOf(false);
    }
}
