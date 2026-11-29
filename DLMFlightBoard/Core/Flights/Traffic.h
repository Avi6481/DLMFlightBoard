#pragma once
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "Core/Config/Config.h"
#include "Core/Common/Geo.h"

namespace Core::Flights
{

struct TrailPoint {
    double lat, lon, t, alt;
};

// One aircraft as reported by an ADS-B source (readsb / ADSBx v2 JSON format).
struct Aircraft {
    std::string hex;       // ICAO 24-bit address, lower case
    std::string callsign;  // trimmed, upper case, e.g. "PAG734"
    std::string reg;       // e.g. "C-GJVW"
    std::string type;      // ICAO type, e.g. "DH8C"
    double lat = 0, lon = 0, altFt = 0, gs = 0, track = 0, vsFpm = 0;
    bool hasPos = false, hasAlt = false, hasTrack = false, hasGs = false, onGround = false;
    double posTime = 0;   // epoch of the last position fix
    double lastSeen = 0;  // epoch of the last message of any kind
    std::vector<TrailPoint> trail;

    Geo::LL ll() const { return {lat, lon}; }
    bool Airborne() const { return !onGround; }
};

// Dead-reckons the last fix forward along its track (capped at maxSec).
Geo::LL PredictPosition(const Aircraft& a, double now, double maxSec = 90);

std::string NormalizeReg(const std::string& r);  // "C-GJVW" -> "CGJVW"

struct FeedHealth {
    double lastOk = 0;        // epoch of last good update (0 = never)
    std::wstring source;      // name of the feed that last succeeded
    std::wstring error;       // last error (cleared on success)
    int count = 0;            // aircraft in last response
    bool demo = false;
};

class TrafficStore {
public:
    void Ingest(std::vector<Aircraft>&& batch, const std::wstring& source, double now);
    void ReportError(const std::wstring& source, const std::wstring& err);
    void SetDemo(bool d);
    std::vector<Aircraft> Snapshot() const;
    FeedHealth Health() const;
    void Prune(double now, double maxAgeSec = 900);

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::string, Aircraft> map_;
    FeedHealth health_;
};

bool ParseAdsbJson(const std::string& body, double now, std::vector<Aircraft>& out, std::string* err);

class FeedPoller {
public:
    ~FeedPoller() { Stop(); }
    void Start(const std::vector<Config::FeedConfig>& feeds, TrafficStore* store);
    void Stop();

private:
    void Run(Config::FeedConfig cfg);
    TrafficStore* store_ = nullptr;
    std::vector<std::thread> threads_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
};
}
