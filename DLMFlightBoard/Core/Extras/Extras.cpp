#include "Core/Extras/Extras.h"

#include <set>

#include "Core/Flights/AeroApi.h"
#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Extras
{

// ====================================================================== weather alerts

int WeatherAlert::Severity() const {
    if (colour == "red" || type == "warning") return 3;
    if (colour == "orange" || type == "watch") return 2;
    if (colour == "yellow" || type == "advisory") return 1;
    return 0;
}

namespace {

bool InRing(const std::vector<Geo::LL>& ring, Geo::LL p) {
    bool in = false;
    for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        const Geo::LL &a = ring[i], &b = ring[j];
        if ((a.lat > p.lat) != (b.lat > p.lat) && p.lon < (b.lon - a.lon) * (p.lat - a.lat) / (b.lat - a.lat) + a.lon)
            in = !in;
    }
    return in;
}

void ReadRings(const Json::Value& coords, std::vector<std::vector<Geo::LL>>& out) {
    // Polygon: [ring][point][lon,lat]
    for (const auto& ring : coords.arr) {
        std::vector<Geo::LL> r;
        for (const auto& pt : ring.arr)
            if (pt.size() >= 2) r.push_back({pt[(size_t)1].num(), pt[(size_t)0].num()});
        if (r.size() >= 3) out.push_back(std::move(r));
    }
}

std::wstring Sentence(std::string s) {
    if (!s.empty()) s[0] = (char)toupper((unsigned char)s[0]);
    return Widen(s);
}

}  // namespace

void AlertService::Start(const Config::Settings& s) {
    Stop();
    cfg_ = s;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    thread_ = std::thread(&AlertService::Run, this);
}

void AlertService::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void AlertService::SetStatic(const std::vector<WeatherAlert>& a) {
    std::lock_guard<std::mutex> lock(mutex_);
    data_ = a;
}

std::vector<WeatherAlert> AlertService::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}

bool AlertService::FetchOnce(const Config::Settings& s) {
    wchar_t bbox[160];
    swprintf_s(bbox, L"%.2f,%.2f,%.2f,%.2f", s.mapMinLon - 2, s.mapMinLat - 1, s.mapMaxLon + 2, s.mapMaxLat + 1);
    std::wstring url = L"https://api.weather.gc.ca/collections/weather-alerts/items?f=json&limit=300&bbox=" + std::wstring(bbox);
    Network::HttpResult r = Network::HttpGet(url, {}, 30000);
    if (!r.ok) {
        Log(L"weather alerts: %s", r.error.c_str());
        return false;
    }
    Json::Value root;
    std::string err;
    if (!Json::Parse(r.body, root, &err)) {
        Log(L"weather alerts: bad data");
        return false;
    }
    double now = AppClock::Now();
    std::map<std::string, WeatherAlert> byId;
    for (const auto& f : root["features"].arr) {
        const auto& p = f["properties"];
        if (p["status_en"].str() == "ended") continue;
        double expires = Flights::ParseIsoUtc(p["expiration_datetime"].str());
        if (expires > 0 && expires < now) continue;
        WeatherAlert a;
        a.name = Sentence(p["alert_name_en"].str());
        a.area = Widen(p["feature_name_en"].str());
        a.nameFr = Sentence(p["alert_name_fr"].str());
        a.areaFr = Widen(p["feature_name_fr"].str());
        if (a.nameFr.empty()) a.nameFr = a.name;
        if (a.areaFr.empty()) a.areaFr = a.area;
        a.type = p["alert_type"].str();
        a.colour = p["risk_colour_en"].str();
        a.ends = Flights::ParseIsoUtc(p["event_end_datetime"].str());
        a.id = p["alert_name_en"].str() + "|" + p["feature_name_en"].str();
        const auto& g = f["geometry"];
        if (g["type"].str() == "Polygon") ReadRings(g["coordinates"], a.rings);
        else if (g["type"].str() == "MultiPolygon")
            for (const auto& poly : g["coordinates"].arr) ReadRings(poly, a.rings);
        WeatherAlert& slot = byId[a.id];
        if (slot.id.empty()) slot = a;
        else slot.rings.insert(slot.rings.end(), a.rings.begin(), a.rings.end());
    }
    std::vector<WeatherAlert> list;
    for (auto& kv : byId) {
        WeatherAlert& a = kv.second;
        for (const auto& ap : s.airports) {
            if (!ap.hasCoords) continue;
            for (const auto& ring : a.rings)
                if (InRing(ring, ap.ll())) {
                    a.airports.push_back(ap.code);
                    break;
                }
        }
        list.push_back(std::move(a));
    }
    std::sort(list.begin(), list.end(), [](const WeatherAlert& x, const WeatherAlert& y) { return x.Severity() > y.Severity(); });
    std::lock_guard<std::mutex> lock(mutex_);
    data_ = std::move(list);
    return true;
}

void AlertService::Run() {
    for (;;) {
        bool ok = FetchOnce(cfg_);
        std::unique_lock<std::mutex> lock(mutex_);
        if (cv_.wait_for(lock, std::chrono::minutes(ok ? 10 : 3), [this] { return stop_; })) return;
    }
}

// ====================================================================== airline routes

bool IsAirlineCallsign(const std::string& cs) {
    if (cs.size() < 4 || cs.size() > 8) return false;
    for (int i = 0; i < 3; ++i)
        if (!isupper((unsigned char)cs[i])) return false;
    return isdigit((unsigned char)cs[3]) != 0;
}

void RouteService::Start() {
    Stop();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    thread_ = std::thread(&RouteService::Run, this);
}

void RouteService::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void RouteService::Seed(const std::string& cs, const std::wstring& airline, const std::wstring& route) {
    std::lock_guard<std::mutex> lock(mutex_);
    cache_[cs] = {true, true, airline, route};
}

bool RouteService::Lookup(const std::string& cs, std::wstring& airline, std::wstring& route) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = cache_.find(cs);
    if (it == cache_.end()) {
        if (!IsAirlineCallsign(cs)) return false;
        cache_[cs] = Entry();
        if (queue_.size() < 50) queue_.push_back(cs);
        cv_.notify_all();
        return false;
    }
    if (!it->second.done || !it->second.found) return false;
    airline = it->second.airline;
    route = it->second.route;
    return true;
}

void RouteService::ResolveNow(const std::string& cs) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cache_.count(cs) && cache_[cs].done) return;
    }
    if (IsAirlineCallsign(cs)) Fetch(cs);
}

void RouteService::Fetch(const std::string& cs) {
    Entry e;
    e.done = true;
    Network::HttpResult r = Network::HttpGet(L"https://api.adsbdb.com/v0/callsign/" + Widen(cs), {}, 15000);
    if (r.ok) {
        Json::Value root;
        std::string err;
        if (Json::Parse(r.body, root, &err)) {
            const auto& fr = root["response"]["flightroute"];
            if (fr.isObject()) {
                std::string o = fr["origin"]["municipality"].str(), d = fr["destination"]["municipality"].str();
                if (!o.empty() && !d.empty()) {
                    e.found = true;
                    e.airline = Widen(fr["airline"]["name"].str());
                    e.route = Widen(o) + L" → " + Widen(d);
                }
            }
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    cache_[cs] = e;
}

void RouteService::Run() {
    for (;;) {
        std::string cs;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (stop_) return;
            cs = queue_.front();
            queue_.pop_front();
        }
        Fetch(cs);
        // Be gentle with a free community API.
        std::unique_lock<std::mutex> lock(mutex_);
        if (cv_.wait_for(lock, std::chrono::milliseconds(1500), [this] { return stop_; })) return;
    }
}

// ====================================================================== northern lights

void AuroraService::Start() {
    Stop();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    thread_ = std::thread(&AuroraService::Run, this);
}

void AuroraService::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void AuroraService::SetStatic(const std::vector<KpBin>& b) {
    std::lock_guard<std::mutex> lock(mutex_);
    data_ = b;
}

std::vector<KpBin> AuroraService::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}

bool AuroraService::FetchOnce() {
    Network::HttpResult r = Network::HttpGet(L"https://services.swpc.noaa.gov/products/noaa-planetary-k-index-forecast.json", {}, 30000);
    if (!r.ok) {
        Log(L"aurora forecast: %s", r.error.c_str());
        return false;
    }
    Json::Value root;
    if (!Json::Parse(r.body, root, nullptr) || !root.isArray()) {
        Log(L"aurora forecast: bad data");
        return false;
    }
    std::vector<KpBin> bins;
    for (const auto& row : root.arr) {
        KpBin b;
        std::string tag, kind;
        if (row.isObject()) {  // current format: {"time_tag", "kp", "observed", ...}
            tag = row["time_tag"].str();
            b.kp = row["kp"].isNumber() ? row["kp"].n : atof(row["kp"].str().c_str());
            kind = row["observed"].str();
        } else if (row.isArray() && row.arr.size() >= 3) {  // older format: header row + arrays
            tag = row.arr[0].str();
            b.kp = atof(row.arr[1].str().c_str());
            kind = row.arr[2].str();
        }
        b.t = Flights::ParseIsoUtc(tag);
        b.predicted = kind == "predicted";
        if (b.t > 0) bins.push_back(b);
    }
    if (bins.empty()) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    data_ = std::move(bins);
    return true;
}

void AuroraService::Run() {
    for (;;) {
        bool ok = FetchOnce();
        std::unique_lock<std::mutex> lock(mutex_);
        if (cv_.wait_for(lock, std::chrono::minutes(ok ? 30 : 5), [this] { return stop_; })) return;
    }
}

AuroraOutlook AuroraFor(const std::vector<KpBin>& bins, double now, Geo::LL where, double minKp) {
    AuroraOutlook o;
    if (bins.empty()) return o;
    // The coming dark window: astronomical-ish darkness (sun 12 deg below the horizon).
    auto dark = [&](double t) { return Geo::SunElevationDeg(where, t) < -12.0; };
    double start = 0, end = 0;
    const double step = 600;
    for (double t = now; t < now + 24 * 3600; t += step) {
        if (dark(t)) {
            start = t;
            break;
        }
    }
    if (start <= 0 || start - now > 12 * 3600) return o;
    for (end = start; end < start + 18 * 3600 && dark(end); end += step) {}
    for (const auto& b : bins) {
        if (b.t + 3 * 3600 <= start || b.t >= end) continue;  // bin outside the dark hours
        if (b.kp > o.kp) {
            o.kp = b.kp;
            o.best = std::max(b.t, start);
        }
        if (b.t <= now && now < b.t + 3 * 3600 && dark(now) && b.kp >= minKp) o.now = true;
    }
    o.level = o.kp >= 5 ? 3 : o.kp >= 4 ? 2 : o.kp >= minKp ? 1 : 0;
    o.showBest = !o.now && o.level > 0 && o.best > start + 1800;
    return o;
}
}
