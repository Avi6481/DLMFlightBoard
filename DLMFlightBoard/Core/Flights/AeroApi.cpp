#include "Core/Flights/AeroApi.h"

#include <ctime>
#include <unordered_map>

#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Flights
{

double ParseIsoUtc(const std::string& s) {
    if (s.size() < 19) return 0;
    tm t{};
    if (sscanf_s(s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min,
                 &t.tm_sec) != 6)
        return 0;
    t.tm_year -= 1900;
    t.tm_mon -= 1;
    time_t e = _mkgmtime(&t);
    return e == (time_t)-1 ? 0 : (double)e;
}

namespace {

std::string AirportCode(const Json::Value& a) {
    for (const char* k : {"code_icao", "code_lid", "code", "code_iata"}) {
        std::string c = a[k].str();
        if (!c.empty()) return ToUpperAscii(c);
    }
    return {};
}

double FirstTime(const Json::Value& f, std::initializer_list<const char*> keys) {
    for (const char* k : keys) {
        double t = ParseIsoUtc(f[k].str());
        if (t > 0) return t;
    }
    return 0;
}

std::string IsoUtc(double epoch) {
    time_t t = (time_t)epoch;
    tm g{};
    gmtime_s(&g, &t);
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &g);
    return buf;
}

}  // namespace

bool ParseAeroApiFlights(const std::string& body, std::vector<ProviderFlight>& out, std::string* err) {
    Json::Value root;
    if (!Json::Parse(body, root, err)) return false;
    std::unordered_map<std::string, size_t> index;
    out.clear();
    bool sawList = false;
    // Later lists win: actual arrivals/departures carry more than the scheduled lists.
    for (const char* list : {"scheduled_arrivals", "scheduled_departures", "arrivals", "departures", "flights"}) {
        const auto& arr = root[list];
        if (!arr.isArray()) continue;
        sawList = true;
        for (const auto& f : arr.arr) {
            ProviderFlight p;
            p.id = f["fa_flight_id"].str();
            p.ident = ToUpperAscii(f["ident"].str());
            p.callsign = ToUpperAscii(f["atc_ident"].str());
            if (p.callsign.empty()) p.callsign = ToUpperAscii(f["ident_icao"].str());
            if (p.callsign.empty()) p.callsign = p.ident;
            p.registration = ToUpperAscii(f["registration"].str());
            p.aircraftType = ToUpperAscii(f["aircraft_type"].str());
            p.origin = AirportCode(f["origin"]);
            p.destination = AirportCode(f["destination"]);
            p.originCity = Widen(ToUpperAscii(f["origin"]["city"].str()));
            p.destinationCity = Widen(ToUpperAscii(f["destination"]["city"].str()));
            p.schedOut = FirstTime(f, {"scheduled_out", "scheduled_off"});
            p.estOut = FirstTime(f, {"estimated_out", "estimated_off"});
            p.actOut = FirstTime(f, {"actual_off", "actual_out"});
            p.schedIn = FirstTime(f, {"scheduled_in", "scheduled_on"});
            p.estIn = FirstTime(f, {"estimated_in", "estimated_on"});
            p.actIn = FirstTime(f, {"actual_on", "actual_in"});
            p.cancelled = f["cancelled"].boolean(false);
            p.diverted = f["diverted"].boolean(false);
            p.progress = f["progress_percent"].isNumber() ? (int)f["progress_percent"].n : -1;
            p.status = f["status"].str();
            if (p.id.empty() || p.origin.empty() || p.destination.empty()) continue;
            if (p.schedOut <= 0 && p.schedIn <= 0) continue;
            auto it = index.find(p.id);
            if (it == index.end()) {
                index[p.id] = out.size();
                out.push_back(std::move(p));
            } else {
                out[it->second] = std::move(p);
            }
        }
    }
    if (!sawList && err) *err = "no flight lists in response";
    return sawList;
}

// ------------------------------------------------------------------ poller

void AeroApiPoller::Start(const Config::Settings& s) {
    Stop();
    cfg_ = s;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
        health_.enabled = s.aeroapi.enabled;
        health_.budget = s.aeroapi.maxCallsPerDay;
    }
    if (!s.aeroapi.enabled) return;
    // Remember today's call count across restarts so the daily budget holds.
    std::string text;
    if (ReadFileUtf8(ExeDir() + L"logs\\aeroapi-usage.txt", text)) {
        int day = 0, count = 0;
        double last = 0;
        if (sscanf_s(text.c_str(), "%d %d %lf", &day, &count, &last) >= 2 && day == LocalDateOf(AppClock::RealNow()).Key()) {
            usageDay_ = day;
            health_.callsToday = count;
            lastCall_ = last;
        }
    }
    thread_ = std::thread(&AeroApiPoller::Run, this);
}

void AeroApiPoller::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

bool AeroApiPoller::LoadFile(const std::wstring& path, std::wstring& err) {
    std::string body;
    if (!ReadFileUtf8(path, body)) {
        err = L"cannot read " + path;
        return false;
    }
    std::vector<ProviderFlight> list;
    std::string perr;
    if (!ParseAeroApiFlights(body, list, &perr)) {
        err = Widen(perr);
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    data_ = std::move(list);
    ++version_;
    health_.enabled = true;
    health_.lastOk = AppClock::Now();
    return true;
}

bool AeroApiPoller::Take(uint64_t& version, std::vector<ProviderFlight>& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (version_ == version) return false;
    version = version_;
    out = data_;
    return true;
}

AeroApiHealth AeroApiPoller::Health() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return health_;
}

void AeroApiPoller::SaveUsage() {
    std::wstring dir = ExeDir() + L"logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    FILE* f = nullptr;
    if (_wfopen_s(&f, (dir + L"\\aeroapi-usage.txt").c_str(), L"w") == 0 && f) {
        fprintf(f, "%d %d %.0f\n", usageDay_, health_.callsToday, lastCall_);
        fclose(f);
    }
}

bool AeroApiPoller::FetchOnce() {
    double now = AppClock::RealNow();
    std::wstring url = L"https://aeroapi.flightaware.com/aeroapi/airports/" + Widen(cfg_.home) +
                       L"/flights?start=" + Widen(IsoUtc(now - 8 * 3600)) + L"&end=" + Widen(IsoUtc(now + 20 * 3600));
    Network::HttpResult r = Network::HttpGet(url, {{L"x-apikey", cfg_.aeroapi.apiKey}}, 20000);
    std::vector<ProviderFlight> list;
    std::string perr;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!r.ok) {
        health_.error = r.status == 401 || r.status == 403 ? L"AeroAPI key rejected" : L"AeroAPI " + r.error;
        Log(L"%s", health_.error.c_str());
        return false;
    }
    if (!ParseAeroApiFlights(r.body, list, &perr)) {
        health_.error = L"AeroAPI bad data: " + Widen(perr);
        return false;
    }
    data_ = std::move(list);
    ++version_;
    health_.lastOk = now;
    health_.error.clear();
    Log(L"AeroAPI: %zu flights for %S (call %d of %d today)", data_.size(), cfg_.home.c_str(), health_.callsToday,
        health_.budget);
    return true;
}

void AeroApiPoller::Run() {
    const Config::AeroApiConfig& c = cfg_.aeroapi;
    double interval = (c.activeEndMin - c.activeStartMin) * 60.0 / std::max(1, c.maxCallsPerDay);
    for (;;) {
        double now = AppClock::RealNow();
        LocalDate d = LocalDateOf(now);
        int minutes = (int)((now - LocalEpoch(d, 0)) / 60.0);
        bool callNow = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (usageDay_ != d.Key()) {
                usageDay_ = d.Key();
                health_.callsToday = 0;
            }
            bool active = minutes >= c.activeStartMin && minutes < c.activeEndMin;
            if (active && health_.callsToday < c.maxCallsPerDay && now - lastCall_ >= interval - 1) {
                callNow = true;
                ++health_.callsToday;
                lastCall_ = now;
            }
        }
        if (callNow) {
            FetchOnce();
            std::lock_guard<std::mutex> lock(mutex_);
            SaveUsage();
        }
        std::unique_lock<std::mutex> lock(mutex_);
        if (cv_.wait_for(lock, std::chrono::seconds(30), [this] { return stop_; })) return;
    }
}
}
