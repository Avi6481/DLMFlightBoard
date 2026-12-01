#pragma once
#include "Aircraft.h"

// Every aircraft the ADS-B feeds report, merged into one picture.
namespace Features::Flights::Traffic
{
    // How often the feeds are asked, slowest first.
    enum class Pace
    {
        Off,    // nothing flying: paused (or adsbIdleSec)
        Cruise, // a flight is cruising: every adsbCruiseMin
        Fast,   // takeoff or landing: every adsbFastSec
        Full    // no FlightAware to go by: each feed's own intervalSec
    };

    extern std::vector<Aircraft> Live; // what the views read; refreshed twice a second

    void Start(); // one polling thread per feed in settings.json
    void Stop();
    void SetPace(Pace pace);
    void CheckNow(); // every feed asks once more, right away
    Pace CurrentPace();
    const wchar_t* PaceName(Pace pace);
    double NextCheckIn(double now); // seconds until the next scheduled check (debug overlay)
    void FetchOnce(); // asks every feed once and waits for the answers (--screenshot)
    void Refresh();
    void Tick(double now);

    double StaleAfterSec(); // no update for this long means tracking is late
    bool Healthy(double now);

    void Ingest(std::vector<Aircraft>&& batch, const std::wstring& source, double now);
    void ReportError(const std::wstring& source, const std::wstring& err);
    void SetDemo(bool d);
    std::vector<Aircraft> Snapshot();
    FeedHealth Health();
    void Prune(double now, double maxAgeSec = 900);
}
