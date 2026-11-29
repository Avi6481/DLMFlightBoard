#include "Core/Flights/Traffic.h"

#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Flights
{

Geo::LL PredictPosition(const Aircraft& a, double now, double maxSec) {
    if (!a.hasPos) return {a.lat, a.lon};
    if (a.onGround || !a.hasTrack || !a.hasGs || a.gs < 40) return {a.lat, a.lon};
    double dt = std::clamp(now - a.posTime, 0.0, maxSec);
    return Geo::Destination({a.lat, a.lon}, a.track, a.gs * dt / 3600.0);
}

std::string NormalizeReg(const std::string& r) {
    std::string out;
    for (char c : r)
        if (c != '-' && c != ' ') out += (char)toupper((unsigned char)c);
    return out;
}

// ------------------------------------------------------------------ store

void TrafficStore::Ingest(std::vector<Aircraft>&& batch, const std::wstring& source, double now) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& in : batch) {
        auto it = map_.find(in.hex);
        if (it == map_.end()) {
            if (in.hasPos) in.trail.push_back({in.lat, in.lon, in.posTime, in.altFt});
            map_.emplace(in.hex, std::move(in));
            continue;
        }
        Aircraft& a = it->second;
        // Keep the freshest data when several feeds report the same aircraft.
        if (in.hasPos && in.posTime + 0.5 < a.posTime) continue;
        if (!in.callsign.empty()) a.callsign = in.callsign;
        if (!in.reg.empty()) a.reg = in.reg;
        if (!in.type.empty()) a.type = in.type;
        a.lastSeen = std::max(a.lastSeen, in.lastSeen);
        if (in.hasAlt) { a.altFt = in.altFt; a.hasAlt = true; }
        a.onGround = in.onGround;
        if (in.hasGs) { a.gs = in.gs; a.hasGs = true; }
        if (in.hasTrack) { a.track = in.track; a.hasTrack = true; }
        a.vsFpm = in.vsFpm;
        if (in.hasPos) {
            a.lat = in.lat;
            a.lon = in.lon;
            a.posTime = in.posTime;
            a.hasPos = true;
            const TrailPoint* last = a.trail.empty() ? nullptr : &a.trail.back();
            if (!last || in.posTime - last->t >= 8 || Geo::DistNm({last->lat, last->lon}, in.ll()) > 1.5)
                a.trail.push_back({in.lat, in.lon, in.posTime, in.altFt});
            // Keep ~40 minutes of history.
            size_t drop = 0;
            while (drop < a.trail.size() && now - a.trail[drop].t > 2400) ++drop;
            if (a.trail.size() - drop > 400) drop = a.trail.size() - 400;
            if (drop) a.trail.erase(a.trail.begin(), a.trail.begin() + (ptrdiff_t)drop);
        }
    }
    health_.lastOk = now;
    health_.source = source;
    health_.error.clear();
    health_.count = (int)batch.size();
}

void TrafficStore::ReportError(const std::wstring& source, const std::wstring& err) {
    std::lock_guard<std::mutex> lock(mutex_);
    health_.error = source + L": " + err;
}

void TrafficStore::SetDemo(bool d) {
    std::lock_guard<std::mutex> lock(mutex_);
    health_.demo = d;
}

std::vector<Aircraft> TrafficStore::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Aircraft> out;
    out.reserve(map_.size());
    for (const auto& kv : map_) out.push_back(kv.second);
    return out;
}

FeedHealth TrafficStore::Health() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return health_;
}

void TrafficStore::Prune(double now, double maxAgeSec) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = map_.begin(); it != map_.end();) {
        if (now - it->second.lastSeen > maxAgeSec) it = map_.erase(it);
        else ++it;
    }
}

// ------------------------------------------------------------------ parsing

bool ParseAdsbJson(const std::string& body, double now, std::vector<Aircraft>& out, std::string* err) {
    Json::Value root;
    if (!Json::Parse(body, root, err)) return false;
    // ADSBx v2 / adsb.lol use "ac"; a local readsb/dump1090 aircraft.json uses "aircraft".
    const Json::Value* list = &root["ac"];
    if (!list->isArray()) list = &root["aircraft"];
    if (!list->isArray()) {
        if (err) *err = "no 'ac' or 'aircraft' array in response";
        return false;
    }
    out.clear();
    out.reserve(list->arr.size());
    for (const auto& v : list->arr) {
        Aircraft a;
        a.hex = v["hex"].str();
        if (a.hex.empty()) continue;
        for (auto& c : a.hex) c = (char)tolower((unsigned char)c);
        if (a.hex[0] == '~') continue;  // TIS-B/anonymous tracks without a stable address
        a.callsign = ToUpperAscii(Trim(v["flight"].str()));
        a.reg = ToUpperAscii(Trim(v["r"].str()));
        a.type = ToUpperAscii(Trim(v["t"].str()));
        double seen = v["seen"].num(0);
        a.lastSeen = now - seen;

        const auto& alt = v["alt_baro"];
        if (alt.isString() && alt.s == "ground") {
            a.onGround = true;
            a.hasAlt = false;
        } else if (alt.isNumber()) {
            a.altFt = alt.n;
            a.hasAlt = true;
        } else if (v["alt_geom"].isNumber()) {
            a.altFt = v["alt_geom"].n;
            a.hasAlt = true;
        }
        if (v["gs"].isNumber()) { a.gs = v["gs"].n; a.hasGs = true; }
        if (v["track"].isNumber()) { a.track = v["track"].n; a.hasTrack = true; }
        else if (v["true_heading"].isNumber()) { a.track = v["true_heading"].n; a.hasTrack = true; }
        a.vsFpm = v["baro_rate"].num(v["geom_rate"].num(0));

        if (v["lat"].isNumber() && v["lon"].isNumber()) {
            a.lat = v["lat"].n;
            a.lon = v["lon"].n;
            a.hasPos = true;
            a.posTime = now - v["seen_pos"].num(seen);
        } else if (v["lastPosition"].isObject()) {
            const auto& lp = v["lastPosition"];
            a.lat = lp["lat"].num();
            a.lon = lp["lon"].num();
            a.hasPos = lp["lat"].isNumber();
            a.posTime = now - lp["seen_pos"].num(60);
        }
        out.push_back(std::move(a));
    }
    return true;
}

// ------------------------------------------------------------------ poller

void FeedPoller::Start(const std::vector<Config::FeedConfig>& feeds, TrafficStore* store) {
    Stop();
    store_ = store;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    for (const auto& f : feeds) threads_.emplace_back(&FeedPoller::Run, this, f);
}

void FeedPoller::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    for (auto& t : threads_)
        if (t.joinable()) t.join();
    threads_.clear();
}

void FeedPoller::Run(Config::FeedConfig cfg) {
    Log(L"feed '%s' polling %s every %.0f s", cfg.name.c_str(), cfg.url.c_str(), cfg.intervalSec);
    int failures = 0;
    for (;;) {
        double t0 = AppClock::RealNow();
        Network::HttpResult r = Network::HttpGet(cfg.url, cfg.headers, 15000);
        if (r.ok) {
            std::vector<Aircraft> list;
            std::string perr;
            if (ParseAdsbJson(r.body, AppClock::Now(), list, &perr)) {
                store_->Ingest(std::move(list), cfg.name, AppClock::Now());
                failures = 0;
            } else {
                store_->ReportError(cfg.name, L"bad data: " + Widen(perr));
                ++failures;
            }
        } else {
            store_->ReportError(cfg.name, r.error);
            if (failures == 0) Log(L"feed '%s' error: %s", cfg.name.c_str(), r.error.c_str());
            ++failures;
        }
        // Back off gently while a feed is failing (max 2 min).
        double wait = cfg.intervalSec * (failures ? std::min(8.0, 1.0 + failures) : 1.0);
        wait = std::min(wait, std::max(cfg.intervalSec, 120.0));
        double remaining = wait - (AppClock::RealNow() - t0);
        std::unique_lock<std::mutex> lock(mutex_);
        if (cv_.wait_for(lock, std::chrono::milliseconds((long long)(std::max(0.2, remaining) * 1000)),
                         [this] { return stop_; }))
            return;
    }
}
}
