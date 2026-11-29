#include "Core/Flights/Tracker.h"

#include <set>

#include "Core/Common/Lang.h"
#include <unordered_map>

namespace Core::Flights
{

namespace {

std::string DateString(const LocalDate& d) {
    char buf[16];
    sprintf_s(buf, "%04d-%02d-%02d", d.year, d.month, d.day);
    return buf;
}

std::string DateKey(const LocalDate& d) {
    char buf[16];
    sprintf_s(buf, "%04d%02d%02d", d.year, d.month, d.day);
    return buf;
}

LocalDate AddDays(const LocalDate& d, int days) { return LocalDateOf(LocalEpoch(d, 12 * 60 + days * 1440)); }

bool OnGroundNear(const Aircraft& a, const Config::Airport* ap) {
    if (a.onGround) return true;
    if (a.hasGs && a.gs < 45) {
        if (!a.hasAlt) return true;
        double elev = ap ? ap->elevFt : 0;
        return a.altFt < elev + 400;
    }
    return false;
}

std::wstring City(const Config::Airport* a) { return a ? TitleCase(a->city) : std::wstring(L"?"); }

}  // namespace

// ====================================================================== formatting

std::wstring FormatAltitude(double ft) {
    wchar_t buf[32];
    if (ft >= 18000) {
        swprintf_s(buf, L"FL%03d", (int)std::lround(ft / 100.0));
    } else {
        int r = (int)std::lround(ft / 100.0) * 100;
        if (r >= 1000) swprintf_s(buf, Lang::T(L"%d,%03d FT", L"%d %03d PI"), r / 1000, r % 1000);
        else swprintf_s(buf, Lang::T(L"%d FT", L"%d PI"), r);
    }
    return buf;
}

std::wstring FormatIdent(const std::string& ident) {
    std::string s = Trim(ident);
    size_t i = 0;
    while (i < s.size() && !isdigit((unsigned char)s[i])) ++i;
    if (i == 0 || i == s.size()) return Widen(s);
    return Widen(s.substr(0, i) + " " + s.substr(i));
}

std::wstring AircraftName(const std::string& t) {
    static const std::pair<const char*, const wchar_t*> names[] = {
        {"DH8A", L"Dash 8-100"},   {"DH8B", L"Dash 8-200"},    {"DH8C", L"Dash 8-300"},  {"DH8D", L"Dash 8-400"},
        {"B190", L"Beech 1900"},   {"BE20", L"King Air 200"},  {"B350", L"King Air 350"}, {"BE9L", L"King Air 90"},
        {"SW4", L"Metro"},         {"PC12", L"Pilatus PC-12"}, {"AT72", L"ATR 72"},       {"AT43", L"ATR 42"},
        {"SF34", L"Saab 340"},     {"CRJ2", L"CRJ-200"},       {"DHC6", L"Twin Otter"},   {"B737", L"Boeing 737"},
    };
    for (const auto& n : names)
        if (t == n.first) return n.second;
    return Widen(t);
}

std::wstring TitleCase(const std::wstring& s) {
    std::wstring out = s;
    bool start = true;
    for (auto& c : out) {
        if (iswalpha(c)) {
            c = start ? towupper(c) : towlower(c);
            start = false;
        } else {
            start = (c == L' ' || c == L'-' || c == L'/' || c == L'.');
        }
    }
    return out;
}

// ====================================================================== setup

void Tracker::SetSchedule(const Config::Schedule& sched) {
    sched_ = sched;
    dirty_ = true;
}

void Tracker::SetProviderFlights(std::vector<ProviderFlight> flights) {
    prov_ = std::move(flights);
    dirty_ = true;
}

std::vector<FlightEvent> Tracker::TakeEvents() {
    std::vector<FlightEvent> out;
    out.swap(events_);
    return out;
}

void Tracker::Emit(const std::function<std::wstring()>& make, Tone tone, EventKind kind) {
    if (!eventsArmed_) return;
    FlightEvent e;
    e.tone = tone;
    e.kind = kind;
    {
        Lang::Scope en(Lang::Language::En);
        e.text = make();
    }
    {
        Lang::Scope fr(Lang::Language::Fr);
        e.textFr = make();
    }
    events_.push_back(std::move(e));
}

const Config::Airport* Tracker::AirportFor(const std::string& code, const std::wstring& city) {
    if (const Config::Airport* a = settings_->FindAirport(code)) return a;
    for (const auto& a : extraAirports_)
        if (a.code == code) return &a;
    Config::Airport a;
    a.code = code;
    a.city = city.empty() ? Widen(code) : city;
    a.name = TitleCase(a.city);
    a.hasCoords = false;
    a.showOnMap = false;
    extraAirports_.push_back(a);
    Log(L"airport %S is not in settings.json - its flights are listed but not drawn on the map", code.c_str());
    return &extraAirports_.back();
}

void Tracker::Instantiate(double now) {
    LocalDate today = LocalDateOf(now);
    if (!dirty_ && today.Key() == instantiatedDay_) return;
    dirty_ = false;
    instantiatedDay_ = today.Key();
    const Config::Airport* home = settings_->Home();
    LocalDate yesterday = AddDays(today, -1);

    auto restore = [&](FlightState& s) {
        auto r = restored_.find(s.key);
        if (r == restored_.end()) return;
        if (r->second.cancelled) {
            s.phase = Phase::Cancelled;  // already logged; stays cancelled while the data says so
            return;
        }
        s.phase = Phase::Landed;
        s.actualDep = r->second.actualDep;
        s.actualArr = r->second.actualArr > 0 ? r->second.actualArr : s.schedArr;
        s.arrivalEstimated = r->second.estimated;
        s.progress = 1;
    };

    std::set<std::string> keep;
    // 1. Hand-entered schedule (schedule.json).
    for (int offset = -1; offset <= 0; ++offset) {
        LocalDate d = AddDays(today, offset);
        std::string ds = DateString(d);
        for (const auto& f : sched_.flights) {
            if (!f.date.empty()) {
                if (f.date != ds) continue;
            } else if (!f.days.empty()) {
                if (std::find(f.days.begin(), f.days.end(), d.wday) == f.days.end()) continue;
            }
            double dep = LocalEpoch(d, f.depMin);
            double arr = LocalEpoch(d, f.arrMin);
            if (offset < 0 && arr + 6 * 3600 < now) continue;
            std::string key = f.flight + "|" + DateKey(d);
            keep.insert(key);
            FlightState& s = states_[key];
            bool fresh = s.key.empty();
            s.key = key;
            s.def = f;
            s.date = d;
            s.from = settings_->FindAirport(f.from);
            s.to = settings_->FindAirport(f.to);
            s.schedDep = dep;
            s.schedArr = arr;
            s.hasProv = false;
            if (fresh) {
                s.estDep = dep;
                s.estArr = arr;
                restore(s);
            }
        }
    }

    // 2. FlightAware flights: enrich a matching schedule entry, or add the flight.
    for (auto& kv : states_)
        if (kv.first.rfind("fa|", 0) != 0) kv.second.hasProv = false;
    for (const auto& pf : prov_) {
        if (!home || (pf.origin != home->code && pf.destination != home->code)) continue;
        double dep = pf.schedOut > 0 ? pf.schedOut : pf.schedIn - 3600;
        double arr = pf.schedIn > 0 ? pf.schedIn : dep + 3600;
        if (arr + 12 * 3600 < now) continue;
        LocalDate d = LocalDateOf(dep);
        FlightState* match = nullptr;
        for (auto& kv : states_) {
            FlightState& s = kv.second;
            if (s.date.Key() != d.Key() || s.def.from != pf.origin || s.def.to != pf.destination) continue;
            if (!keep.count(kv.first) && !s.isAuto) continue;
            bool same = (!s.def.callsign.empty() && NormalizeReg(s.def.callsign) == NormalizeReg(pf.callsign)) ||
                        NormalizeReg(s.def.flight) == NormalizeReg(pf.ident);
            if (same) {
                match = &s;
                break;
            }
        }
        if (match) {
            match->hasProv = true;
            match->prov = pf;
            if (match->def.callsign.empty()) match->def.callsign = pf.callsign;
            continue;
        }
        std::string key = "fa|" + pf.id;
        keep.insert(key);
        FlightState& s = states_[key];
        bool fresh = s.key.empty();
        s.key = key;
        s.def = Config::ScheduledFlight();
        s.def.flight = Narrow(FormatIdent(pf.ident));
        s.def.from = pf.origin;
        s.def.to = pf.destination;
        s.def.callsign = pf.callsign;
        s.def.registration = pf.registration;
        s.def.aircraft = AircraftName(pf.aircraftType);
        s.date = d;
        s.from = AirportFor(pf.origin, pf.originCity);
        s.to = AirportFor(pf.destination, pf.destinationCity);
        s.schedDep = dep;
        s.schedArr = arr;
        s.hasProv = true;
        s.prov = pf;
        if (fresh) {
            s.estDep = dep;
            s.estArr = arr;
            restore(s);
        }
    }

    // 3. Flights picked up from ADS-B stay until tomorrow.
    for (const auto& kv : states_)
        if (kv.second.isAuto && kv.second.date.Key() >= yesterday.Key()) keep.insert(kv.first);

    for (auto it = states_.begin(); it != states_.end();) {
        if (!keep.count(it->first)) it = states_.erase(it);
        else ++it;
    }
}

// ====================================================================== matching

bool Tracker::Consistent(const FlightState& s, const Aircraft& a, double now, bool idMatch, double& score) const {
    if (!s.Geo()) return false;
    Geo::LL p = a.ll(), O = s.from->ll(), D = s.to->ll();
    double dO = Geo::DistNm(p, O), dD = Geo::DistNm(p, D), total = std::max(1.0, Geo::DistNm(O, D));

    bool ground = OnGroundNear(a, dO < dD ? s.from : s.to);
    if (ground) {
        if (!idMatch) return false;  // too ambiguous without an ID
        if (dO < 6 && s.phase == Phase::Scheduled) {
            if (now < s.schedDep - 4 * 3600) return false;
            score = std::fabs(now - s.schedDep) / 60.0 * 0.3;
            return true;
        }
        if (dD < 6 && (s.phase == Phase::Airborne || s.phase == Phase::Approach)) {
            score = 0;
            return true;
        }
        // Already parked at the destination well after departure time (e.g. the app was off).
        if (dD < 6 && s.phase == Phase::Scheduled && now > s.schedDep + 0.5 * s.BlockSec()) {
            score = 5;
            return true;
        }
        return false;
    }

    // Still short of this leg's origin (e.g. PAG4330 flying Toronto -> North Bay before its
    // North Bay -> Detour Lake leg): not this leg yet.
    if (dO > 3 && std::fabs(Geo::AngleDiff(Geo::BearingDeg(O, p), Geo::BearingDeg(O, D))) > 100) return false;

    double xt = Geo::CrossTrackNm(O, D, p);
    double brg = Geo::BearingDeg(p, D);
    double diff = a.hasTrack ? std::fabs(Geo::AngleDiff(a.track, brg)) : 0;
    if (dD > 12 && diff > 100) return false;  // flying away from this leg's destination

    if (idMatch) {
        if (xt > 150 && dO > 40 && dD > 40) return false;
    } else {
        if (s.phase != Phase::Scheduled && s.phase != Phase::Airborne &&
            s.phase != Phase::Approach)
            return false;
        if (xt > 15 || (dD > 15 && diff > 30)) return false;
        if (a.hasAlt && a.altFt > 28000) return false;
        if (dO + dD > total * 1.08 + 8) return false;
        if (now < s.schedDep - 3600 || now > s.schedArr + 2 * 3600) return false;
        // Near the big airports many flights share the same heading (Toronto -> North Bay /
        // Sudbury / Timmins), so only pair by route where traffic is sparse: inbound close to
        // the mine, or just after leaving it. Once paired, keep following the same aircraft.
        const Config::Airport* home = settings_->Home();
        bool sticky = s.autoMatched && s.hex == a.hex;
        bool nearDest = s.to == home && dD < settings_->autoMatchWithinNm;
        bool leavingHome = s.from == home && dO < 40;
        if (!sticky && !nearDest && !leavingHome) return false;
    }

    double frac = std::clamp(dO / total, 0.0, 1.0);
    double expected = s.schedDep + frac * s.BlockSec();
    double timeErrMin = std::fabs(now - expected) / 60.0;
    score = xt * 0.5 + diff * 0.1 + timeErrMin * 0.3 + (idMatch ? 0 : 20);
    return true;
}

// Keeps the path of every flight in or out of home for today's map layer. A point every
// nautical mile is plenty at map scale and keeps a long day to a few thousand points.
void Tracker::RecordTrack(const FlightState& s, Geo::LL p, bool ground, double now) {
    const Config::Airport* home = settings_->Home();
    if (!home || ground || !s.from || !s.to || (s.from != home && s.to != home)) return;
    int day = LocalDateOf(now).Key();
    if (day != trackDay_) {
        dayTracks_.clear();
        trackDay_ = day;
    }
    TrackLog& t = dayTracks_[s.key];
    if (t.pts.empty()) {
        t.from = s.from->code;
        t.to = s.to->code;
    }
    if (t.pts.size() >= 1500 || (!t.pts.empty() && Geo::DistNm(t.pts.back(), p) < 1.0)) return;
    t.pts.push_back(p);
    if (onTrackPoint_) onTrackPoint_(s.key, t, p);
}

void Tracker::BuildTracks(double now, ViewModel& vm) const {
    vm.tracks.clear();
    if (trackDay_ != LocalDateOf(now).Key()) return;  // yesterday's paths are gone at midnight
    for (const auto& kv : dayTracks_) {
        const TrackLog& t = kv.second;
        if (t.pts.empty()) continue;
        DayTrack d;
        d.key = kv.first;
        d.pts = t.pts;
        const Config::Airport* from = settings_->FindAirport(t.from);
        const Config::Airport* to = settings_->FindAirport(t.to);
        auto it = states_.find(kv.first);
        const FlightState* s = it == states_.end() ? nullptr : &it->second;
        // Read back from the log with no flight behind it: only keep paths that really reached
        // or left the mine (not a leg that turned out to land somewhere else).
        if (!s && settings_->Home()) {
            Geo::LL h = settings_->Home()->ll();
            if (std::min(Geo::DistNm(t.pts.front(), h), Geo::DistNm(t.pts.back(), h)) > 45) continue;
        }
        // Radar coverage ends well before the strip, so the first / last miles are drawn as a
        // dotted stretch: we know the aircraft flew it, we just didn't see it.
        if (from && from->hasCoords && Geo::DistNm(from->ll(), t.pts.front()) > 2.0) {
            d.hasStart = true;
            d.start = from->ll();
        }
        if (s && s->phase == Phase::Landed && to && to->hasCoords && Geo::DistNm(t.pts.back(), to->ll()) > 2.0) {
            d.hasEnd = true;
            d.end = to->ll();
        }
        if (d.pts.size() + (d.hasStart ? 1 : 0) + (d.hasEnd ? 1 : 0) < 2) continue;
        vm.tracks.push_back(std::move(d));
    }
}

void Tracker::ApplyFix(FlightState& s, const Aircraft& a, double now) {
    s.hex = a.hex;
    s.hasFix = true;
    s.lastPos = a.ll();
    s.lastPosTime = a.posTime;
    s.lastAlt = a.hasAlt ? a.altFt : 0;
    s.lastGs = a.hasGs ? a.gs : 0;
    s.lastTrack = a.track;
    s.signalLost = now - a.posTime > 75;

    Geo::LL p = a.ll();
    double dO = Geo::DistNm(p, s.from->ll()), dD = Geo::DistNm(p, s.to->ll());
    double total = std::max(1.0, Geo::DistNm(s.from->ll(), s.to->ll()));
    bool ground = OnGroundNear(a, dO < dD ? s.from : s.to);
    RecordTrack(s, p, ground, now);

    switch (s.phase) {
        case Phase::Scheduled:
            if (ground && dD < 6 && dO > 6) {
                s.phase = Phase::Landed;
                s.actualArr = now;
                s.arrivalEstimated = true;
                s.arrivalTimeUnknown = true;
                s.progress = 1;
            } else if (!ground && dO > 1.5) {
                s.phase = Phase::Airborne;
                // First seen already well away from the field: back-calculate wheels-up.
                double gs = std::max(a.hasGs ? a.gs : 0.0, 120.0);
                s.actualDep = dO > 8 ? a.posTime - dO / gs * 3600.0 - 60 : a.posTime;
                s.actualDep = std::max(s.actualDep, s.schedDep - 3 * 3600);
            }
            break;
        case Phase::Airborne:
        case Phase::Approach:
            if (ground && dD < 6) {
                s.phase = Phase::Landed;
                s.actualArr = a.posTime;
                s.arrivalEstimated = false;
                s.progress = 1;
            } else if (dD < 15 && (!a.hasAlt || a.altFt < s.to->elevFt + 6000)) {
                s.phase = Phase::Approach;
            } else if (dD >= 18) {
                s.phase = Phase::Airborne;
            }
            break;
        default: break;
    }

    if (s.phase == Phase::Airborne || s.phase == Phase::Approach) {
        double raw = a.posTime + RemainingSec(dD, a.hasGs ? a.gs : 0);
        if (s.eta <= 0) {
            s.eta = raw;
        } else {
            double dt = std::max(0.0, now - s.lastEtaUpdate);
            s.eta += (raw - s.eta) * (1.0 - std::exp(-dt / 40.0));
        }
        s.lastEtaUpdate = now;
        s.progress = std::clamp(1.0 - dD / total, 0.0, 1.0);
    }
}

// Seconds to touchdown, fitted to 21 real CDT9 approaches (Nov 2026): mean error +-0.5 min
// (the earlier fixed allowance ran ~2 min late). Far out the aircraft is often still climbing,
// so its momentary ground speed under-reads; use at least the typical cruise speed there.
double Tracker::RemainingSec(double distNm, double gsKt) const {
    double v = gsKt > 80 ? gsKt : settings_->defaultCruiseKt;
    if (distNm > 55) v = std::max(v, settings_->defaultCruiseKt);
    double shape = distNm >= 25 ? 1.0 : 0.4 + 0.6 * std::max(0.0, distNm - 3.0) / 22.0;
    return distNm / v * 3600.0 + settings_->approachPadMin * 60.0 * shape;
}

void Tracker::NoFix(FlightState& s, double now) {
    if (s.phase != Phase::Airborne && s.phase != Phase::Approach) return;
    if (!s.Geo()) return;  // FlightAware-only flight: Estimate() handles it
    double total = std::max(1.0, Geo::DistNm(s.from->ll(), s.to->ll()));
    if (!s.hasFix) {
        // Departed (by hand or per FlightAware) but never seen: follow the estimate.
        double dep = s.actualDep > 0 ? s.actualDep : s.schedDep;
        if (s.eta <= 0) s.eta = (s.hasProv && s.prov.estIn > 0) ? s.prov.estIn : dep + s.BlockSec();
        s.progress = std::clamp((now - dep) / std::max(60.0, s.eta - dep), 0.0, 1.0);
        if (now > s.eta + 20 * 60) {
            s.phase = Phase::Landed;
            s.actualArr = s.eta;
            s.arrivalEstimated = true;
        }
        return;
    }
    double age = now - s.lastPosTime;
    if (age > 75) s.signalLost = true;
    double dLast = Geo::DistNm(s.lastPos, s.to->ll());
    double gs = std::max(s.lastGs, 90.0);
    double dNow = std::max(0.0, dLast - gs * age / 3600.0);
    s.progress = std::clamp(1.0 - dNow / total, 0.0, 1.0);
    if (!s.signalLost) return;
    if (dNow < 15) s.phase = Phase::Approach;

    double eta = s.eta > 0 ? s.eta : s.lastPosTime + RemainingSec(dLast, gs);
    // ADS-B normally ends ~25 NM out at a remote strip. Low and close when it dropped out:
    // keep counting down and call the landing at the estimate.
    bool lowAndClose = dLast < settings_->lostSignalLandedNm && s.lastAlt < s.to->elevFt + 12000;
    if ((lowAndClose && now >= eta + 60) || now > eta + 20 * 60) {
        s.phase = Phase::Landed;
        s.actualArr = eta;
        s.arrivalEstimated = true;
        s.progress = 1;
    }
}

const FlightState* Tracker::InboundOf(const FlightState& s) const {
    if (!s.def.inbound.empty()) {
        for (const auto& kv : states_) {
            const FlightState& o = kv.second;
            if (&o != &s && o.def.flight == s.def.inbound && o.date.Key() == s.date.Key()) return &o;
        }
        return nullptr;
    }
    if (s.def.registration.empty()) return nullptr;
    const FlightState* best = nullptr;
    for (const auto& kv : states_) {
        const FlightState& o = kv.second;
        if (&o == &s || o.def.registration != s.def.registration || o.def.to != s.def.from) continue;
        if (o.schedArr > s.schedDep) continue;
        if (!best || o.schedArr > best->schedArr) best = &o;
    }
    return best;
}

const FlightState* Tracker::OutboundOf(const FlightState& s) const {
    for (const auto& kv : states_) {
        const FlightState& o = kv.second;
        if (&o != &s && o.phase != Phase::Cancelled && InboundOf(o) == &s) return &o;
    }
    return nullptr;
}

void Tracker::Estimate(FlightState& s, double now, bool feedHealthy) {
    const std::string& st = s.def.status;
    double manualDep = s.def.estDepMin >= 0 ? LocalEpoch(s.date, s.def.estDepMin) : 0;
    double manualArr = s.def.estArrMin >= 0 ? LocalEpoch(s.date, s.def.estArrMin) : 0;

    if (st == "CANCELLED" || st == "CANCELED") {
        s.phase = Phase::Cancelled;
        return;
    }
    if (s.phase == Phase::Cancelled) s.phase = Phase::Scheduled;  // no longer cancelled

    if (s.hasProv) {
        const ProviderFlight& p = s.prov;
        if (p.cancelled && st.empty()) {
            s.phase = Phase::Cancelled;
            return;
        }
        if (p.actIn > 0) {
            s.phase = Phase::Landed;
            s.actualArr = p.actIn;
            if (p.actOut > 0) s.actualDep = p.actOut;
            s.arrivalEstimated = false;
            s.arrivalTimeUnknown = false;
            s.progress = 1;
        } else if (p.actOut > 0 && s.phase == Phase::Scheduled) {
            s.phase = Phase::Airborne;
            s.actualDep = p.actOut;
        }
        if ((s.phase == Phase::Airborne || s.phase == Phase::Approach) && !s.hasFix && p.estIn > 0) s.eta = p.estIn;
    }

    if ((st == "LANDED" || st == "ARRIVED") && s.phase != Phase::Landed) {
        s.phase = Phase::Landed;
        if (s.actualArr <= 0) s.actualArr = manualArr > 0 ? manualArr : s.schedArr;
        s.arrivalEstimated = true;
    }
    if (st == "DEPARTED" && s.phase == Phase::Scheduled) {
        s.phase = Phase::Airborne;
        s.actualDep = manualDep > 0 ? manualDep : s.schedDep;
    }

    switch (s.phase) {
        case Phase::Scheduled: {
            double provDep = (s.hasProv && s.prov.estOut > 0) ? s.prov.estOut : 0;
            double dep = manualDep > 0 ? manualDep : (provDep > 0 ? provDep : s.schedDep);
            if (const FlightState* in = InboundOf(s)) {
                if (in->phase != Phase::Cancelled) {
                    double inArr = in->phase == Phase::Landed ? in->actualArr : in->estArr;
                    dep = std::max(dep, inArr + settings_->turnaroundMin * 60.0);
                }
            }
            // A trackable flight that should have left but hasn't been seen airborne is running late.
            // (With FlightAware data the estimate above already says so.)
            bool trackable = (s.HasIds() || s.autoMatched) && feedHealthy && !s.hasProv && !s.isAuto;
            s.noUpdate = false;
            if (trackable && st.empty() && manualDep <= 0 && now > s.schedDep + 3 * 3600) {
                s.noUpdate = true;  // hours late and never seen: stop guessing
                s.estDep = s.schedDep;
                s.estArr = s.schedArr;
                break;
            }
            if (trackable && st != "ON TIME" && now > dep + settings_->departureGraceMin * 60.0) dep = now + 5 * 60.0;
            s.estDep = dep;
            if (manualArr > 0) s.estArr = std::max(manualArr, dep + 60);
            else if (s.hasProv && s.prov.estIn > 0 && dep <= provDep + 60) s.estArr = s.prov.estIn;
            else s.estArr = dep + s.BlockSec();
            break;
        }
        case Phase::Airborne:
        case Phase::Approach:
        case Phase::Landed: {
            // We see wheels-up; the board shows when it left the stand. At CDT9 that is ~10 min
            // earlier (measured), so a normal departure doesn't read as late.
            double taxi = s.from == settings_->Home() ? settings_->taxiOutMin * 60.0 : 0.0;
            s.estDep = s.actualDep > 0 ? s.actualDep - taxi : s.schedDep;
            if (s.phase == Phase::Landed) s.estArr = s.actualArr;
            else s.estArr = s.eta > 0 ? s.eta : s.estDep + s.BlockSec();
            break;
        }
        default: break;
    }
}

// Any flight by a tracked operator (PAG = Perimeter) heading into or out of the mine is added
// even if nobody typed it into the schedule - free, from ADS-B alone.
// The airport an aircraft is coming down into, if it's low and descending close to one that
// isn't home (or already on the ground there). PAG 4310 on 16 Nov 2026 flew north past
// Sudbury to line up for its runway: pointed at the mine, but landing in Sudbury.
static const Config::Airport* LandingElsewhere(const Config::Settings& st, const Aircraft& a) {
    const Config::Airport* home = st.Home();
    if (!home || !a.hasPos) return nullptr;
    if (Geo::DistNm(a.ll(), home->ll()) < 40) return nullptr;
    for (const auto& ap : st.airports) {
        if (!ap.hasCoords || ap.code == home->code) continue;
        double d = Geo::DistNm(a.ll(), ap.ll());
        if (a.onGround && d < 5) return &ap;
        if (a.onGround || d > 30 || !a.hasAlt) continue;
        double agl = a.altFt - ap.elevFt;
        // descending, or low and not climbing (a departure climbing out doesn't count)
        if (agl < 7000 && (a.vsFpm < -300 || (agl < 3000 && a.vsFpm < 200))) return &ap;
    }
    return nullptr;
}

void Tracker::AutoPickup(double now, const std::vector<const Aircraft*>& live, std::unordered_set<std::string>& usedHex) {
    const Config::Airport* home = settings_->Home();
    if (!home || settings_->callsignPrefixes.empty()) return;
    LocalDate today = LocalDateOf(now);
    LocalDate yesterday = AddDays(today, -1);
    for (const Aircraft* a : live) {
        if (usedHex.count(a->hex) || a->callsign.empty()) continue;
        bool prefix = false;
        for (const auto& p : settings_->callsignPrefixes)
            if (!p.empty() && a->callsign.rfind(p, 0) == 0) prefix = true;
        if (!prefix || !a->Airborne() || !a->hasTrack || !a->hasGs || a->gs < 80 || now - a->posTime > 90) continue;

        // Already on the board under this callsign and still flying?
        bool known = false;
        for (const auto& kv : states_) {
            const FlightState& s = kv.second;
            if (s.date.Key() < yesterday.Key() || s.phase == Phase::Landed || s.phase == Phase::Cancelled) continue;
            if (NormalizeReg(s.def.callsign) == a->callsign) known = true;
        }
        if (known) continue;

        Geo::LL p = a->ll();
        double dHome = Geo::DistNm(p, home->ll());
        Geo::LL first = a->trail.empty() ? p : Geo::LL{a->trail.front().lat, a->trail.front().lon};
        bool inbound = dHome > 3 && dHome < 320 &&
                       std::fabs(Geo::AngleDiff(a->track, Geo::BearingDeg(p, home->ll()))) < 20;
        if (inbound && LandingElsewhere(*settings_, *a)) inbound = false;  // landing somewhere else first
        if (inbound) {
            // A stop on the way (PAG 4330 flies Toronto -> North Bay -> here under one callsign):
            // it isn't coming here yet. It's picked up when it leaves the stop.
            for (const auto& ap : settings_->airports) {
                if (!ap.hasCoords || ap.code == home->code) continue;
                double dAp = Geo::DistNm(p, ap.ll());
                if (dAp > 5 && dAp < dHome - 15 &&
                    std::fabs(Geo::AngleDiff(a->track, Geo::BearingDeg(p, ap.ll()))) < 12) {
                    inbound = false;
                    break;
                }
            }
        }
        // Coverage near the strip starts ~25 NM out, so a departure is often first seen there.
        bool outbound = dHome < 120 && Geo::DistNm(first, home->ll()) < 45 &&
                        std::fabs(Geo::AngleDiff(a->track, Geo::BearingDeg(home->ll(), p))) < 45;
        // After a restart the aircraft has no history here, and mid-flight it can point at a
        // town on the way rather than the mine (PAG 4310 climbing out of Sudbury flies straight at
        // Timmins). Today's saved path says where this leg started and that it's coming here:
        // pick it back up if the aircraft is where that path left off, still heading in.
        std::string resumeKey;
        const Config::Airport* resumeFrom = nullptr;
        if (!inbound && !outbound && dHome > 45 && !LandingElsewhere(*settings_, *a)) {
            std::string prefixKey = "auto|" + a->callsign + "|" + DateKey(today) + "|in";
            for (const auto& kv : dayTracks_) {
                const TrackLog& t = kv.second;
                if (kv.first.rfind(prefixKey, 0) != 0 || states_.count(kv.first) || t.pts.empty() || t.to != home->code) continue;
                Geo::LL last = t.pts.back();
                if (Geo::DistNm(last, p) < 40 && dHome <= Geo::DistNm(last, home->ll()) + 10) {
                    resumeKey = kv.first;
                    resumeFrom = settings_->FindAirport(t.from);
                }
            }
            if (!resumeKey.empty()) inbound = true;
        }
        if (!inbound && !outbound) continue;

        const Config::Airport* other = resumeFrom;
        double best = 1e9;
        for (const auto& ap : settings_->airports) {
            if (resumeFrom) break;
            if (!ap.hasCoords || ap.code == home->code) continue;
            if (inbound) {
                double d = Geo::DistNm(p, ap.ll());
                double behind = std::fabs(Geo::AngleDiff(Geo::BearingDeg(p, ap.ll()), a->track + 180));
                double score = d < 12 ? d : (behind < 25 ? 100 + d : (Geo::DistNm(first, ap.ll()) < 30 ? 1000 + d : 1e9));
                if (score < best) { best = score; other = &ap; }
            } else {
                double off = std::fabs(Geo::AngleDiff(Geo::BearingDeg(home->ll(), ap.ll()), a->track));
                if (off < 20 && off < best) { best = off; other = &ap; }
            }
        }
        if (!other && outbound) continue;  // can't name where it's going
        if (!other) {
            extraAirports_.push_back(Config::Airport());
            Config::Airport& x = extraAirports_.back();
            x.code = "";
            x.city = L"—";
            x.name = L"First seen in flight";
            x.lat = first.lat;
            x.lon = first.lon;
            x.showOnMap = false;
            other = &x;
        }

        // Same callsign again today (a later leg): number it rather than skip it.
        std::string key = "auto|" + a->callsign + "|" + DateKey(today) + (inbound ? "|in" : "|out");
        if (!resumeKey.empty()) key = resumeKey;  // carry on the same path
        // (a new leg also skips paths saved earlier today, so two legs never share one line)
        auto taken = [&](const std::string& k) { return states_.count(k) || (k != resumeKey && dayTracks_.count(k)); };
        for (int leg = 2; taken(key) && leg < 10; ++leg)
            key = "auto|" + a->callsign + "|" + DateKey(today) + (inbound ? "|in" : "|out") + std::to_string(leg);
        if (states_.count(key)) continue;
        FlightState& s = states_[key];
        s.key = key;
        s.isAuto = true;
        s.date = today;
        s.def.flight = Narrow(FormatIdent(a->callsign));
        s.def.callsign = a->callsign;
        s.def.registration = a->reg;
        s.def.aircraft = AircraftName(a->type);
        s.from = inbound ? other : home;
        s.to = inbound ? home : other;
        s.def.from = s.from->code;
        s.def.to = s.to->code;
        double gs = std::max(a->gs, 120.0);
        s.schedDep = a->trail.empty() ? now : a->trail.front().t;
        s.schedArr = s.schedDep + Geo::DistNm(s.from->ll(), s.to->ll()) / gs * 3600.0 + settings_->approachPadMin * 60.0;
        s.estDep = s.schedDep;
        s.estArr = s.schedArr;
        ApplyFix(s, *a, now);
        usedHex.insert(a->hex);
        Log(L"picked up %S (%s -> %s) from ADS-B", a->callsign.c_str(), s.from->city.c_str(), s.to->city.c_str());
        Emit([&] {
            return FormatIdent(a->callsign) +
                   (inbound ? Lang::T(L" from ", L" de ") + City(s.from) + Lang::T(L" is on its way in", L" est en route vers ici")
                            : Lang::T(L" to ", L" vers ") + City(s.to) + Lang::T(L" has departed", L" a décollé"));
        }, Tone::Info, inbound ? EventKind::PickedUp : EventKind::Departed);
    }
}

// ====================================================================== update

void Tracker::Update(double now, const std::vector<Aircraft>& traffic, bool feedHealthy) {
    if (!settings_) return;
    feedHealthy_ = feedHealthy;
    Instantiate(now);

    std::vector<const Aircraft*> live;
    for (const auto& a : traffic)
        if (a.hasPos && now - a.posTime < 600) live.push_back(&a);

    struct Pair {
        double score;
        FlightState* s;
        const Aircraft* a;
        bool id;
    };
    std::vector<Pair> pairs;
    for (auto& kv : states_) {
        FlightState& s = kv.second;
        if (!s.Geo()) continue;
        if (s.phase == Phase::Landed || s.phase == Phase::Cancelled) continue;
        if (now < s.schedDep - 4 * 3600) continue;
        bool hasIds = s.HasIds();
        std::string reg = NormalizeReg(s.def.registration);
        std::string cs = NormalizeReg(s.def.callsign);
        for (const Aircraft* a : live) {
            bool idMatch = hasIds && ((!cs.empty() && a->callsign == cs) || (!reg.empty() && NormalizeReg(a->reg) == reg) ||
                                      (!s.def.hex.empty() && a->hex == s.def.hex));
            bool autoCand = !hasIds && settings_->autoMatch;
            if (!idMatch && !autoCand) continue;
            double sc = 0;
            if (!Consistent(s, *a, now, idMatch, sc)) continue;
            if (s.hex == a->hex) sc -= 50;  // stick with the aircraft we already have
            pairs.push_back({sc, &s, a, idMatch});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair& x, const Pair& y) { return x.score < y.score; });
    std::unordered_set<std::string> usedHex;
    std::unordered_map<FlightState*, const Aircraft*> assigned;
    for (const auto& p : pairs) {
        if (usedHex.count(p.a->hex) || assigned.count(p.s)) continue;
        usedHex.insert(p.a->hex);
        assigned[p.s] = p.a;
        p.s->autoMatched = !p.id;
    }

    // A route-paired aircraft that is still clearly visible but no longer fits the flight was
    // the wrong aircraft: drop it and go back to the schedule instead of treating it as lost.
    for (auto& kv : states_) {
        FlightState& s = kv.second;
        if (!s.autoMatched || s.hex.empty() || assigned.count(&s)) continue;
        if (s.phase != Phase::Airborne && s.phase != Phase::Approach) continue;
        bool stillVisible = false;
        for (const Aircraft* a : live)
            if (a->hex == s.hex && now - a->posTime < 75) stillVisible = true;
        if (!stillVisible) continue;
        Log(L"%s: dropped route match %S (aircraft left the route)", Widen(s.def.flight).c_str(), s.hex.c_str());
        s.phase = Phase::Scheduled;
        s.hex.clear();
        s.autoMatched = false;
        s.hasFix = false;
        s.signalLost = false;
        s.eta = 0;
        s.actualDep = 0;
        s.progress = -1;
    }

    // A flight picked up as coming here that is now landing somewhere else (a stop, a
    // diversion): it isn't coming here on this leg. Take it off; the next leg is picked up
    // when it leaves.
    for (auto it = states_.begin(); it != states_.end();) {
        FlightState& s = it->second;
        auto as = assigned.find(&s);
        const Config::Airport* stop = nullptr;
        if (s.isAuto && s.to == settings_->Home() && s.phase != Phase::Landed && s.phase != Phase::Cancelled &&
            as != assigned.end())
            stop = LandingElsewhere(*settings_, *as->second);
        if (!stop) {
            ++it;
            continue;
        }
        Log(L"%s: landing in %s, not here - taken off", Widen(s.def.flight).c_str(), stop->city.c_str());
        std::wstring flight = Widen(s.def.flight);
        const Config::Airport* ap = stop;
        Emit([&] {
            return flight + Lang::T(L" is landing in ", L" atterrit à ") + City(ap) + Lang::T(L" first", L" d’abord");
        }, Tone::Info, EventKind::Info);
        usedHex.erase(as->second->hex);
        dayTracks_.erase(it->first);
        it = states_.erase(it);
    }

    std::unordered_map<std::string, Phase> before;
    for (auto& kv : states_) before[kv.first] = kv.second.phase;

    for (auto& kv : states_) {
        FlightState& s = kv.second;
        if (!s.from || !s.to) continue;
        auto it = assigned.find(&s);
        if (it != assigned.end()) {
            const Aircraft& a = *it->second;
            if (now - a.posTime > 75 && s.hasFix && s.hex == a.hex) NoFix(s, now);
            else ApplyFix(s, a, now);
        } else {
            NoFix(s, now);
        }
    }
    AutoPickup(now, live, usedHex);

    // Arrivals first so departures can wait on their inbound aircraft.
    for (int pass = 0; pass < 2; ++pass)
        for (auto& kv : states_) {
            FlightState& s = kv.second;
            if (!s.from || !s.to) continue;
            bool dependent = InboundOf(s) != nullptr;
            if ((pass == 0) == !dependent) Estimate(s, now, feedHealthy);
        }

    for (auto& kv : states_) {
        auto b = before.find(kv.first);
        if (b == before.end()) continue;  // brand-new (announced by AutoPickup if relevant)
        Announce(kv.second, b->second, now);
        bool done = kv.second.phase == Phase::Landed || kv.second.phase == Phase::Cancelled;
        if (onCompleted_ && done && b->second != kv.second.phase) onCompleted_(kv.second);
    }
    eventsArmed_ = true;
}

void Tracker::Announce(FlightState& s, Phase was, double now) {
    const Config::Airport* home = settings_->Home();
    if (!s.from || !s.to || !home) return;
    bool arrival = s.to == home, departure = s.from == home;
    if (!arrival && !departure) return;
    std::wstring name = Widen(s.def.flight);
    double sched = arrival ? s.schedArr : s.schedDep;
    double est = arrival ? s.estArr : s.estDep;
    int delay = (int)std::lround((est - sched) / 60.0);

    if (!eventsArmed_) {
        // First pass after start: take the current state as the baseline, announce only changes.
        s.announcedDelay = std::max(0, delay);
        return;
    }
    if (was != s.phase) {
        if (s.phase == Phase::Airborne && was == Phase::Scheduled) {
            if (arrival)
                Emit([&] {
                    return name + Lang::T(L" departed ", L" a décollé de ") + City(s.from) + Lang::T(L"  ·  lands about ", L"  ·  atterrit vers ") +
                           FormatHHMM(s.estArr);
                }, Tone::Info, EventKind::Departed);
            else
                Emit([&] { return name + Lang::T(L" to ", L" vers ") + City(s.to) + Lang::T(L" has departed", L" a décollé"); }, Tone::Info, EventKind::Departed);
        } else if (s.phase == Phase::Approach && was == Phase::Airborne && arrival) {
            Emit([&] {
                return name + Lang::T(L" from ", L" de ") + City(s.from) + Lang::T(L" is on final approach", L" est en approche finale");
            }, Tone::Good, EventKind::Approach);
        } else if (s.phase == Phase::Landed && arrival) {
            const FlightState* out = OutboundOf(s);
            Emit([&] {
                std::wstring text = name + Lang::T(L" from ", L" de ") + City(s.from) +
                                    (s.arrivalEstimated ? Lang::T(L" has arrived", L" est arrivé") : Lang::T(L" has landed", L" a atterri"));
                if (out)
                    text += Lang::T(L"  ·  next departure ", L"  ·  prochain départ ") + Widen(out->def.flight) + Lang::T(L" at ", L" à ") +
                            FormatHHMM(out->estDep);
                return text;
            }, Tone::Good, EventKind::Landed);
        } else if (s.phase == Phase::Cancelled) {
            Emit([&] {
                return name + (arrival ? Lang::T(L" from ", L" de ") + City(s.from) : Lang::T(L" to ", L" vers ") + City(s.to)) +
                       Lang::T(L" is cancelled", L" est annulé");
            }, Tone::Bad, EventKind::Cancelled);
        }
    }
    bool active = s.phase != Phase::Landed && s.phase != Phase::Cancelled && !s.noUpdate && !s.isAuto;
    if (active && !(departure && s.phase != Phase::Scheduled)) {
        if (delay >= 10 && delay - s.announcedDelay >= 10) {
            Emit([&] {
                return name + Lang::T(L" now expected ", L" maintenant prévu à ") + FormatHHMM(est) + L"  ·  " +
                       std::to_wstring(delay) + Lang::T(L" min late", L" min de retard");
            }, Tone::Warn, EventKind::Delayed);
            s.announcedDelay = delay;
        } else if (s.announcedDelay >= 10 && delay <= settings_->onTimeToleranceMin) {
            Emit([&] { return name + Lang::T(L" is back on time", L" est de nouveau à l'heure"); }, Tone::Good, EventKind::OnTime);
            s.announcedDelay = 0;
        }
    }
}

// ====================================================================== board rows

Tone Tracker::PunctualityTone(double delayMin) const {
    if (delayMin > settings_->onTimeToleranceMin) return Tone::Warn;
    if (delayMin < -settings_->onTimeToleranceMin) return Tone::Early;
    return Tone::Good;
}

std::wstring Tracker::DeltaText(double delayMin) const {
    int m = (int)std::lround(delayMin);
    if (std::fabs(delayMin) <= settings_->onTimeToleranceMin) return Lang::T(L"ON TIME", L"À L'HEURE");
    wchar_t buf[48];
    int am = std::abs(m);
    if (Lang::Fr()) {
        // "RETARD 20 MIN" / "AVANCE 1 H 05"
        if (am >= 60) swprintf_s(buf, L"%s %d H %02d", m > 0 ? L"RETARD" : L"AVANCE", am / 60, am % 60);
        else swprintf_s(buf, L"%s %d MIN", m > 0 ? L"RETARD" : L"AVANCE", am);
    } else {
        if (am >= 60) swprintf_s(buf, L"%dH %02dM %s", am / 60, am % 60, m > 0 ? L"LATE" : L"EARLY");
        else swprintf_s(buf, L"%d MIN %s", am, m > 0 ? L"LATE" : L"EARLY");
    }
    return buf;
}

BoardRow Tracker::MakeRow(const FlightState& s, double now, bool departure) const {
    BoardRow r;
    r.key = s.key;
    r.flight = Widen(s.def.flight);
    r.sub = s.def.aircraft;
    if (!s.def.registration.empty()) r.sub += (r.sub.empty() ? L"" : L"  ·  ") + Widen(s.def.registration);
    if (r.sub.empty()) r.sub = s.def.op;
    const Config::Airport* other = departure ? s.to : s.from;
    r.place = other ? other->city : Widen(departure ? s.def.to : s.def.from);
    r.placeSub = other ? other->name + (other->code.empty() ? L"" : L"  ·  " + Widen(other->code)) : L"";
    if (!s.def.route.empty()) {
        // Multi-stop departures show the whole trip in the big line ("NORTH BAY → TORONTO").
        if (departure) {
            r.place = Lang::Upper(s.def.route);
        } else {
            r.placeSub = s.def.route;
        }
    }
    r.live = s.hasFix && !s.signalLost && !s.hex.empty();

    // The people in the room are leaving: for a departure, say where its aircraft is; for an
    // arrival, say which departure it turns into.
    if (departure && s.phase == Phase::Scheduled) {
        if (const FlightState* in = InboundOf(s)) {
            switch (in->phase) {
                case Phase::Landed:
                    r.placeSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->def.flight) +
                                 (in->arrivalEstimated ? Lang::T(L" has arrived", L" arrivé") : Lang::T(L" has landed", L" posé"));
                    r.placeSubTone = Tone::Good;
                    break;
                case Phase::Airborne:
                case Phase::Approach:
                    r.placeSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->def.flight) + Lang::T(L"  ·  lands ", L"  ·  atterrit ") +
                                 FormatHHMM(in->estArr);
                    r.placeSubTone = Tone::Info;
                    break;
                case Phase::Cancelled:
                    r.placeSub = Lang::T(L"Inbound ", L"Vol entrant ") + Widen(in->def.flight) + Lang::T(L" cancelled", L" annulé");
                    r.placeSubTone = Tone::Bad;
                    break;
                default:
                    r.placeSub = Lang::T(L"Inbound due ", L"Vol entrant prévu ") + FormatHHMM(in->estArr);
                    r.placeSubTone = Tone::Muted;
                    break;
            }
        }
    } else if (!departure && s.phase != Phase::Cancelled) {
        if (const FlightState* out = OutboundOf(s)) {
            r.placeSub = Lang::T(L"Next departure ", L"Prochain départ ") + Widen(out->def.flight) + L"  ·  " + FormatHHMM(out->estDep);
            r.placeSubTone = Tone::Neutral;
        }
    }

    double sched = departure ? s.schedDep : s.schedArr;
    double est = departure ? s.estDep : s.estArr;
    double delay = (est - sched) / 60.0;
    r.sched = s.isAuto ? L"—" : FormatHHMM(sched);
    r.est = FormatHHMM(est);
    r.sortKey = (s.phase == Phase::Cancelled) ? sched : est;
    bool trackable = (s.HasIds() || s.autoMatched || s.hasProv) && (feedHealthy_ || s.hasProv);
    const std::string& st = s.def.status;
    r.done = s.phase == Phase::Landed || s.phase == Phase::Cancelled ||
             (departure && (s.phase == Phase::Airborne || s.phase == Phase::Approach));

    if (s.phase == Phase::Cancelled) {
        r.status = Lang::T(L"CANCELLED", L"ANNULÉ");
        r.statusTone = Tone::Bad;
        r.est = L"—";
        r.estTone = Tone::Muted;
        r.delta = s.def.remark;
        r.deltaTone = Tone::Muted;
        return r;
    }
    if (s.hasProv && s.prov.diverted) {
        r.status = Lang::T(L"DIVERTED", L"DÉROUTÉ");
        r.statusTone = Tone::Bad;
        r.estTone = Tone::Muted;
        r.delta = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
        r.deltaTone = Tone::Muted;
        r.done = true;
        return r;
    }

    r.estTone = PunctualityTone(delay);
    r.delta = DeltaText(delay);
    r.deltaTone = r.estTone;
    if (s.isAuto) {
        r.estTone = Tone::Info;
        r.delta = Lang::T(L"NOT ON TODAY'S SCHEDULE", L"HORS HORAIRE AUJOURD'HUI");
        r.deltaTone = Tone::Muted;
        r.unscheduled = true;
    }

    if (s.noUpdate) {
        r.status = Lang::T(L"NO UPDATE", L"SANS INFO");
        r.statusTone = Tone::Neutral;
        r.est = L"—";
        r.estTone = Tone::Muted;
        r.delta = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
        r.deltaTone = Tone::Muted;
        r.sortKey = sched;
        return r;
    }
    if (s.phase == Phase::Landed && s.arrivalTimeUnknown) {
        r.status = Lang::T(L"ARRIVED", L"ARRIVÉ");
        r.statusTone = Tone::Info;
        r.est = L"—";
        r.estTone = Tone::Muted;
        r.delta = L"";
        r.progress = departure ? 1.0 : -1.0;
        return r;
    }

    if (!departure) {
        switch (s.phase) {
            case Phase::Landed:
                r.status = s.arrivalEstimated ? Lang::T(L"ARRIVED", L"ARRIVÉ") : Lang::T(L"LANDED", L"ATTERRI");
                r.statusTone = Tone::Info;
                break;
            case Phase::Approach:
                r.status = Lang::T(L"ARRIVING", L"EN APPROCHE");
                r.statusTone = s.isAuto ? Tone::Info : r.estTone;
                r.pulse = true;
                r.progress = s.progress;
                break;
            case Phase::Airborne:
                r.status = Lang::T(L"EN ROUTE", L"EN VOL");
                r.statusTone = s.isAuto ? Tone::Info : r.estTone;
                r.progress = s.progress;
                break;
            default:
                if (st == "DELAYED" || delay > settings_->onTimeToleranceMin) {
                    r.status = Lang::T(L"DELAYED", L"RETARDÉ");
                    r.statusTone = Tone::Warn;
                } else if (trackable || st == "ON TIME") {
                    r.status = Lang::T(L"ON TIME", L"À L'HEURE");
                    r.statusTone = Tone::Good;
                } else {
                    r.status = now > s.schedDep ? Lang::T(L"EXPECTED", L"ATTENDU") : Lang::T(L"SCHEDULED", L"PRÉVU");
                    r.statusTone = Tone::Neutral;
                    r.estTone = Tone::Neutral;
                    r.delta = L"";
                }
                break;
        }
    } else {
        switch (s.phase) {
            case Phase::Airborne:
            case Phase::Approach:
            case Phase::Landed:
                r.status = s.phase == Phase::Landed ? Lang::T(L"ARRIVED", L"ARRIVÉ") : Lang::T(L"DEPARTED", L"PARTI");
                r.statusTone = Tone::Info;
                r.progress = s.phase == Phase::Landed ? 1.0 : s.progress;
                r.delta = (s.phase == Phase::Landed ? Lang::T(L"ARRIVED ", L"ARRIVÉ ") : Lang::T(L"ARRIVES ", L"ARRIVÉE ")) +
                          FormatHHMM(s.estArr);
                r.deltaTone = Tone::Info;
                break;
            default: {
                const FlightState* in = InboundOf(s);
                if (st == "DELAYED" || delay > settings_->onTimeToleranceMin) {
                    r.status = Lang::T(L"DELAYED", L"RETARDÉ");
                    r.statusTone = Tone::Warn;  // the aircraft line under the city says why
                } else if (trackable || st == "ON TIME" ||
                           (in && (in->phase == Phase::Airborne || in->phase == Phase::Approach ||
                                   in->phase == Phase::Landed || ((in->HasIds() || in->autoMatched) && feedHealthy_)))) {
                    r.status = Lang::T(L"ON TIME", L"À L'HEURE");
                    r.statusTone = Tone::Good;
                } else {
                    r.status = Lang::T(L"SCHEDULED", L"PRÉVU");
                    r.statusTone = Tone::Neutral;
                    r.estTone = Tone::Neutral;
                    r.delta = L"";
                }
                // What people in the lounge actually want: how long until they go.
                double mins = (s.estDep - now) / 60.0;
                if (mins > 0.5 && mins < 180) {
                    int m = (int)std::ceil(mins);
                    wchar_t cd[32];
                    if (m >= 60) swprintf_s(cd, Lang::T(L"IN %dH %02dM", L"DANS %d H %02d"), m / 60, m % 60);
                    else swprintf_s(cd, Lang::T(L"IN %d MIN", L"DANS %d MIN"), m);
                    r.delta = r.delta.empty() ? std::wstring(cd) : r.delta + L"  ·  " + cd;
                }
                break;
            }
        }
    }
    if (!s.def.remark.empty() && r.delta.empty()) {
        r.delta = s.def.remark;
        r.deltaTone = Tone::Muted;
    }
    return r;
}

void Tracker::BuildNext(double now, NextFlight& n) const {
    n = NextFlight();
    const Config::Airport* home = settings_->Home();
    const FlightState* best = nullptr;
    for (const auto& kv : states_) {
        const FlightState& s = kv.second;
        if (s.from != home || !s.to) continue;
        if (s.phase != Phase::Scheduled) continue;
        if (now > s.estDep + 3 * 3600) continue;
        if (!best || s.estDep < best->estDep) best = &s;
    }
    if (best) {
        BoardRow r = MakeRow(*best, now, true);
        n.valid = true;
        n.key = best->key;
        n.flight = r.flight;
        n.aircraft = best->def.aircraft;
        n.destCity = r.place;
        n.destCode = best->def.to;
        n.schedDep = best->schedDep;
        n.estDep = best->estDep;
        n.estArr = best->estArr;
        n.status = r.status;
        n.statusTone = r.statusTone;
        n.timeTone = r.estTone;
        n.pulse = r.pulse;
        double delay = (best->estDep - best->schedDep) / 60.0;
        double mins = (best->estDep - now) / 60.0;
        std::wstring cd;
        if (best->noUpdate) {
            cd = Lang::T(L"CHECK WITH DISPATCH", L"VOIR LA RÉPARTITION");
        } else if (mins > 0.5) {
            int m = (int)std::ceil(mins);
            wchar_t b[32];
            if (m >= 60) swprintf_s(b, Lang::T(L"IN %dH %02dM", L"DANS %d H %02d"), m / 60, m % 60);
            else swprintf_s(b, Lang::T(L"IN %d MIN", L"DANS %d MIN"), m);
            cd = b;
        } else {
            cd = Lang::T(L"DEPARTING NOW", L"DÉPART IMMINENT");
        }
        if (!best->noUpdate && delay > settings_->onTimeToleranceMin) cd = DeltaText(delay) + L"  ·  " + cd;
        n.countdown = cd;
        n.countdownTone = best->noUpdate ? Tone::Muted : PunctualityTone(delay);

        if (const FlightState* in = InboundOf(*best)) {
            n.aircraftKey = in->key;
            n.aircraftFrom = in->from ? TitleCase(in->from->city) : L"";
            std::wstring fl = Widen(in->def.flight);
            switch (in->phase) {
                case Phase::Scheduled:
                    n.aircraftPhase = 1;
                    n.aircraftText = fl + Lang::T(L" leaves ", L" quitte ") + n.aircraftFrom + Lang::T(L" ", L" à ") +
                                     FormatHHMM(in->estDep) + Lang::T(L"  ·  lands here ", L"  ·  atterrit ici ") +
                                     FormatHHMM(in->estArr);
                    break;
                case Phase::Airborne:
                case Phase::Approach: {
                    n.aircraftPhase = 2;
                    n.aircraftProgress = in->progress;
                    std::wstring dist;
                    if (in->hasFix && in->Geo()) {
                        double age = std::max(0.0, now - in->lastPosTime);
                        double d = std::max(0.0, Geo::DistNm(in->lastPos, home->ll()) -
                                                     std::max(in->lastGs, 90.0) * age / 3600.0);
                        dist = Lang::T(L"", L"à ") + std::to_wstring((int)std::lround(d)) + Lang::T(L" NM out  ·  ", L" NM  ·  ");
                    }
                    n.aircraftText = fl + Lang::T(L" from ", L" de ") + n.aircraftFrom + L"  ·  " + dist +
                                     Lang::T(L"lands ", L"atterrit ") + FormatHHMM(in->estArr);
                    break;
                }
                case Phase::Landed:
                    n.aircraftPhase = 3;
                    n.aircraftText = in->arrivalTimeUnknown
                                         ? std::wstring(Lang::T(L"On the ground here", L"Au sol ici"))
                                         : fl + (in->arrivalEstimated ? Lang::T(L" arrived about ", L" arrivé vers ")
                                                                      : Lang::T(L" landed ", L" a atterri à ")) +
                                               FormatHHMM(in->actualArr) + Lang::T(L"  ·  on the ground here", L"  ·  au sol ici");
                    break;
                case Phase::Cancelled:
                    n.aircraftPhase = 4;
                    n.aircraftText = fl + Lang::T(L" from ", L" de ") + n.aircraftFrom +
                                     Lang::T(L" is cancelled  ·  check with dispatch", L" est annulé  ·  voir la répartition");
                    break;
            }
        }
        return;
    }

    // Nothing left today: the next operating day.
    LocalDate today = LocalDateOf(now);
    for (int off = 1; off <= 7; ++off) {
        LocalDate d = AddDays(today, off);
        std::string ds = DateString(d);
        const Config::ScheduledFlight* f = nullptr;
        double t = 0;
        for (const auto& c : sched_.flights) {
            if (c.from != home->code || c.status == "CANCELLED") continue;
            if (!c.date.empty() ? c.date != ds
                                : (!c.days.empty() && std::find(c.days.begin(), c.days.end(), d.wday) == c.days.end()))
                continue;
            double ct = LocalEpoch(d, c.depMin);
            if (!f || ct < t) {
                f = &c;
                t = ct;
            }
        }
        if (!f) continue;
        const Config::Airport* to = settings_->FindAirport(f->to);
        n.valid = true;
        n.laterDay = true;
        n.key = "later|" + f->flight;
        n.flight = Widen(f->flight);
        n.aircraft = f->aircraft;
        n.destCode = f->to;
        if (!f->route.empty()) {
            n.destCity = Lang::Upper(f->route);
        } else {
            n.destCity = to ? to->city : Widen(f->to);
        }
        n.dayLabel = off == 1 ? Lang::T(L"TOMORROW", L"DEMAIN") : Lang::Day(d.wday);
        n.schedDep = n.estDep = t;
        n.estArr = LocalEpoch(d, f->arrMin);
        n.status = Lang::T(L"SCHEDULED", L"PRÉVU");
        n.statusTone = Tone::Neutral;
        n.timeTone = Tone::Neutral;
        n.countdown = n.dayLabel;
        n.countdownTone = Tone::Neutral;
        return;
    }
}

void Tracker::Build(double now, const std::vector<Aircraft>& traffic, ViewModel& vm) const {
    vm = ViewModel();  // every list is rebuilt from scratch (overhead and upcoming used to pile up)
    vm.notice = sched_.notice;
    if (!settings_) return;
    const Config::Airport* home = settings_->Home();
    if (!home) return;

    std::unordered_map<std::string, const Aircraft*> byHex;
    for (const auto& a : traffic) byHex[a.hex] = &a;
    std::unordered_set<std::string> trackedHex;

    BuildNext(now, vm.next);
    BuildTracks(now, vm);
    vm.night = false;

    for (const auto& kv : states_) {
        const FlightState& s = kv.second;
        if (!s.from || !s.to) continue;
        bool arrival = s.to == home, departure = s.from == home;

        if (arrival) {
            bool show = true;
            if (s.phase == Phase::Landed) show = now - s.actualArr < settings_->landedHoldMin * 60;
            else if (s.phase == Phase::Cancelled) show = now < s.schedArr + 2 * 3600;
            else if (s.phase == Phase::Scheduled) show = now < s.estArr + 3 * 3600;
            if (show) vm.arrivals.push_back(MakeRow(s, now, false));
        }
        if (departure) {
            bool show = true;
            if (s.phase == Phase::Airborne || s.phase == Phase::Approach || s.phase == Phase::Landed)
                show = now - s.estDep < settings_->departedHoldMin * 60;
            else if (s.phase == Phase::Cancelled) show = now < s.schedDep + 2 * 3600;
            else show = now < s.estDep + 3 * 3600;
            if (show) vm.departures.push_back(MakeRow(s, now, true));
        }

        // ---- map aircraft
        if ((s.phase != Phase::Airborne && s.phase != Phase::Approach) || !s.Geo()) continue;
        MapPlane p;
        p.key = s.key;
        p.tracked = true;
        p.label = Widen(s.def.flight);
        p.hasDest = true;
        p.dest = s.to->ll();
        double delay = (s.estArr - s.schedArr) / 60.0;
        p.tone = s.isAuto ? (s.to == home ? Tone::Accent : Tone::Info) : PunctualityTone(delay);
        auto it = s.hex.empty() ? byHex.end() : byHex.find(s.hex);
        if (it != byHex.end() && !s.signalLost) {
            const Aircraft& a = *it->second;
            p.hex = a.hex;
            p.pos = PredictPosition(a, now);
            p.track = a.track;
            p.line2 = (a.hasAlt ? FormatAltitude(a.altFt) : std::wstring(L"ALT —")) +
                      (a.hasGs ? L"  ·  " + std::to_wstring((int)std::lround(a.gs)) + L" KT" : L"");
            trackedHex.insert(a.hex);
        } else if (s.hasFix) {
            double age = now - s.lastPosTime;
            double dLast = Geo::DistNm(s.lastPos, s.to->ll());
            double moved = std::min(dLast, std::max(s.lastGs, 90.0) * age / 3600.0);
            p.pos = dLast > 0.1 ? Geo::Intermediate(s.lastPos, s.to->ll(), moved / dLast) : s.lastPos;
            p.track = Geo::BearingDeg(p.pos, s.to->ll());
            p.estimated = true;
            p.line2 = Lang::T(L"BELOW RADAR COVERAGE · EST.", L"HORS COUVERTURE RADAR · EST.");
            if (!s.hex.empty()) trackedHex.insert(s.hex);
        } else {
            p.pos = Geo::Intermediate(s.from->ll(), s.to->ll(), std::clamp(s.progress, 0.0, 1.0));
            p.track = Geo::BearingDeg(p.pos, s.to->ll());
            p.estimated = true;
            p.line2 = Lang::T(L"NOT TRACKED · EST. POSITION", L"NON SUIVI · POSITION EST.");
        }
        double mins = (s.estArr - now) / 60.0;
        if (mins < 1.0) p.line3 = Lang::T(L"LANDING NOW", L"ATTERRISSAGE");
        else p.line3 = Lang::T(L"ETA ", L"ARRIVÉE ") + FormatHHMM(s.estArr) + L"  ·  " + std::to_wstring((int)std::ceil(mins)) + L" MIN";
        vm.planes.push_back(p);
    }

    // ---- unscheduled aircraft near home + background traffic
    for (const auto& a : traffic) {
        if (!a.hasPos || trackedHex.count(a.hex)) continue;
        if (now - a.posTime > 180) continue;
        Geo::LL pos = PredictPosition(a, now);
        double dHome = Geo::DistNm(pos, home->ll());
        bool ground = OnGroundNear(a, home);
        bool approaching = !ground && a.hasTrack &&
                           std::fabs(Geo::AngleDiff(a.track, Geo::BearingDeg(pos, home->ll()))) < 60;
        if (settings_->autoDetect && !ground && approaching && dHome < settings_->autoDetectNm &&
            (!a.hasAlt || a.altFt < settings_->autoDetectMaxAltFt)) {
            double gs = (a.hasGs && a.gs > 60) ? a.gs : 150.0;
            double eta = a.posTime + dHome / gs * 3600.0 + 120;
            BoardRow r;
            r.key = "adsb|" + a.hex;
            r.flight = !a.callsign.empty() ? FormatIdent(a.callsign) : Widen(!a.reg.empty() ? a.reg : ToUpperAscii(a.hex));
            r.sub = AircraftName(a.type);
            if (!a.reg.empty() && !a.callsign.empty()) r.sub += (r.sub.empty() ? L"" : L"  ·  ") + Widen(a.reg);
            r.place = Lang::T(L"UNSCHEDULED", L"NON PRÉVU");
            r.placeSub = Lang::T(L"Detected near ", L"Détecté près de ") + home->name;
            r.sched = L"—";
            r.est = FormatHHMM(eta);
            r.estTone = Tone::Info;
            r.status = Lang::T(L"ARRIVING", L"EN APPROCHE");
            r.statusTone = Tone::Info;
            r.pulse = true;
            r.live = true;
            r.unscheduled = true;
            r.sortKey = eta;
            vm.arrivals.push_back(r);

            MapPlane p;
            p.key = r.key;
            p.hex = a.hex;
            p.pos = pos;
            p.track = a.track;
            p.tracked = true;
            p.tone = sched_.flights.empty() ? Tone::Accent : Tone::Info;
            p.label = r.flight;
            p.line2 = (a.hasAlt ? FormatAltitude(a.altFt) : std::wstring(L"ALT —")) +
                      (a.hasGs ? L"  ·  " + std::to_wstring((int)std::lround(a.gs)) + L" KT" : L"");
            p.line3 = Lang::T(L"ETA ", L"ARRIVÉE ") + FormatHHMM(eta);
            p.hasDest = true;
            p.dest = home->ll();
            vm.planes.push_back(p);
            continue;
        }
        if (settings_->showOtherTraffic && dHome < settings_->otherTrafficNm) {
            MapPlane p;
            p.key = "bg|" + a.hex;
            p.hex = a.hex;
            p.pos = pos;
            p.track = a.track;
            p.onGround = ground;
            p.tone = Tone::Muted;
            vm.planes.push_back(p);
        }
    }

    // ---- departures on the coming days (fills the board on quiet days)
    {
        LocalDate today = LocalDateOf(now);
        for (int off = 1; off <= 7 && vm.upcoming.size() < 8; ++off) {
            LocalDate d = AddDays(today, off);
            std::string ds = DateString(d);
            std::vector<std::pair<double, const Config::ScheduledFlight*>> dayList;
            for (const auto& f : sched_.flights) {
                if (f.from != home->code || f.status == "CANCELLED") continue;
                if (!f.date.empty() ? f.date != ds
                                    : (!f.days.empty() && std::find(f.days.begin(), f.days.end(), d.wday) == f.days.end()))
                    continue;
                dayList.push_back({LocalEpoch(d, f.depMin), &f});
            }
            std::sort(dayList.begin(), dayList.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
            for (const auto& [t, f] : dayList) {
                if (vm.next.laterDay && Widen(f->flight) == vm.next.flight && t == vm.next.estDep) continue;  // in the card
                const Config::Airport* to = settings_->FindAirport(f->to);
                std::wstring dest = !f->route.empty() ? f->route : (to ? TitleCase(to->city) : Widen(f->to));
                vm.upcoming.push_back({off == 1 ? Lang::T(L"TOMORROW", L"DEMAIN") : Lang::Day(d.wday), Widen(f->flight), dest, t});
                if (vm.upcoming.size() >= 8) break;
            }
        }
    }

    // ---- airliners passing overhead (the "something cool" when the board is quiet)
    if (settings_->showOtherTraffic)
    for (const auto& a : traffic) {
        if (!a.hasPos || trackedHex.count(a.hex) || a.callsign.empty() || a.onGround) continue;
        if (!a.hasAlt || a.altFt < 8000 || now - a.posTime > 120) continue;
        Geo::LL pos = PredictPosition(a, now);
        double d = Geo::DistNm(home->ll(), pos);
        if (d > settings_->overheadNm) continue;
        OverheadItem it;
        it.hex = a.hex;
        it.callsign = a.callsign;
        it.type = AircraftName(a.type);
        it.altFt = a.altFt;
        it.distNm = d;
        it.dir = Lang::Compass8((int)std::floor((Geo::BearingDeg(home->ll(), pos) + 22.5) / 45.0));
        vm.overhead.push_back(it);
    }
    std::sort(vm.overhead.begin(), vm.overhead.end(),
              [](const OverheadItem& x, const OverheadItem& y) { return x.distNm < y.distNm; });
    if (vm.overhead.size() > 8) vm.overhead.resize(8);

    // ---- night screen: only the clock and the schedule decide - nobody switches it.
    // Quiet when no departure is due within wakeBeforeMin, nothing in or out of home is in the
    // air, nothing landed or left in the last nightAfterLastMin, and no unknown aircraft is
    // heading in.
    if (settings_->nightEnabled) {
        double after = settings_->nightAfterLastMin * 60.0;
        bool busy = false;
        for (const auto& kv : states_) {
            const FlightState& s = kv.second;
            if (!s.from || !s.to || (s.from != home && s.to != home)) continue;
            if (s.phase == Phase::Airborne || s.phase == Phase::Approach) busy = true;
            if (s.phase == Phase::Landed && s.to == home && now - s.actualArr < after) busy = true;
            if ((s.phase == Phase::Airborne || s.phase == Phase::Approach || s.phase == Phase::Landed) &&
                s.from == home && now - std::max(s.actualDep, s.estDep) < after)
                busy = true;
        }
        for (const auto& r : vm.arrivals)
            if (r.unscheduled) busy = true;
        bool soon = vm.next.valid && vm.next.estDep - now < settings_->nightWakeBeforeMin * 60.0;
        // Without a schedule nothing says when the next flight is, so night is also bounded by
        // the clock: only between nightFrom and nightTo.
        LocalDate ld = LocalDateOf(now);
        int mins = (int)std::floor((now - LocalEpoch(ld, 0)) / 60.0);
        bool nightHours = settings_->nightFromMin > settings_->nightToMin ? (mins >= settings_->nightFromMin || mins < settings_->nightToMin)
                                                            : (mins >= settings_->nightFromMin && mins < settings_->nightToMin);
        vm.night = !busy && !soon && (nightHours || vm.next.valid);
    }

    // ---- what's coming to the mine right now, soonest first (live, schedule or not)
    for (const auto& kv : states_) {
        const FlightState& s = kv.second;
        if (s.to != home || !s.from) continue;
        bool flying = s.phase == Phase::Airborne || s.phase == Phase::Approach;
        bool justIn = s.phase == Phase::Landed && s.actualArr > 0 && now - s.actualArr < 10 * 60;
        if (!flying && !justIn) continue;
        InboundInfo f;
        f.key = s.key;
        f.flight = Widen(s.def.flight);
        f.aircraft = s.def.aircraft;
        f.fromCity = s.from->city;
        f.fromCode = s.from->code;
        f.eta = flying ? s.estArr : s.actualArr;
        f.left = s.actualDep > 0 ? s.actualDep : s.schedDep;
        f.estimated = flying ? (s.signalLost || !s.hasFix) : s.arrivalEstimated;
        f.stage = !flying ? 3 : f.estimated ? 2 : s.phase == Phase::Approach ? 1 : 0;
        f.progress = flying ? s.progress : 1.0;
        if (flying && s.hasFix) {
            double age = std::max(0.0, now - s.lastPosTime);
            f.lastSeen = s.lastPosTime;
            f.altFt = s.lastAlt;
            f.gsKt = s.lastGs;
            f.distNm = std::max(0.0, Geo::DistNm(s.lastPos, home->ll()) - (f.estimated ? std::max(s.lastGs, 90.0) * age / 3600.0 : 0.0));
        }
        vm.inbound.push_back(f);
    }
    std::sort(vm.inbound.begin(), vm.inbound.end(), [](const InboundInfo& a, const InboundInfo& b) {
        if ((a.stage == 3) != (b.stage == 3)) return a.stage != 3;  // still flying first
        return a.eta < b.eta;
    });

    // ---- what actually came and went today, newest first
    {
        LocalDate today = LocalDateOf(now);
        for (const auto& kv : states_) {
            const FlightState& s = kv.second;
            if (!s.from || !s.to || s.date.Key() != today.Key()) continue;
            if (s.to == home && s.phase == Phase::Landed && s.actualArr > 0)
                vm.today.push_back({true, Widen(s.def.flight), TitleCase(s.from->city), s.actualArr, s.arrivalEstimated});
            if (s.from == home && (s.phase == Phase::Airborne || s.phase == Phase::Approach || s.phase == Phase::Landed)) {
                double t = s.actualDep > 0 ? s.actualDep : s.schedDep;
                if (t > 0) vm.today.push_back({false, Widen(s.def.flight), TitleCase(s.to->city), t, s.isAuto});
            }
        }
        std::sort(vm.today.begin(), vm.today.end(), [](const TodayItem& a, const TodayItem& b) { return a.time > b.time; });
    }
    vm.hasSchedule = !sched_.flights.empty();

    auto byKey = [](const BoardRow& x, const BoardRow& y) { return x.sortKey < y.sortKey; };
    std::stable_sort(vm.arrivals.begin(), vm.arrivals.end(), byKey);
    std::stable_sort(vm.departures.begin(), vm.departures.end(), byKey);

    // Empty section: say when the next one is instead of leaving a blank board.
    auto nextOf = [&](bool arrival) -> std::wstring {
        LocalDate today = LocalDateOf(now);
        for (int off = 0; off <= 7; ++off) {
            LocalDate d = AddDays(today, off);
            std::string ds = DateString(d);
            const Config::ScheduledFlight* best = nullptr;
            double bestT = 0;
            for (const auto& f : sched_.flights) {
                if ((arrival ? f.to : f.from) != home->code || f.status == "CANCELLED") continue;
                if (!f.date.empty() ? f.date != ds
                                    : (!f.days.empty() && std::find(f.days.begin(), f.days.end(), d.wday) == f.days.end()))
                    continue;
                double t = LocalEpoch(d, arrival ? f.arrMin : f.depMin);
                if (t <= now) continue;
                if (!best || t < bestT) {
                    best = &f;
                    bestT = t;
                }
            }
            if (best) {
                const Config::Airport* other = settings_->FindAirport(arrival ? best->from : best->to);
                std::wstring place = other ? TitleCase(other->city) : Widen(arrival ? best->from : best->to);
                std::wstring when = off == 0   ? std::wstring(Lang::T(L"later today", L"plus tard aujourd'hui"))
                                    : off == 1 ? std::wstring(Lang::T(L"tomorrow", L"demain"))
                                    : Lang::Fr() ? Lang::Lower(Lang::Day(d.wday))
                                                 : TitleCase(Lang::Day(d.wday));
                return Lang::T(L"Next: ", L"Prochain : ") + Widen(best->flight) +
                       (arrival ? Lang::T(L" from ", L" de ") : Lang::T(L" to ", L" vers ")) + place + L"  ·  " + when + L" " +
                       FormatHHMM(bestT);
            }
        }
        return L"";
    };
    if (vm.arrivals.empty()) vm.nextArrival = nextOf(true);
    if (vm.departures.empty()) vm.nextDeparture = nextOf(false);
}
}
