#pragma once
#include "Aircraft.h"

// Every aircraft the ADS-B feeds report, merged into one picture.
namespace Features::Flights::Traffic
{
    extern std::vector<Aircraft> Live; // what the views read; refreshed twice a second

    void Start(); // one polling thread per feed in settings.json
    void Stop();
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
