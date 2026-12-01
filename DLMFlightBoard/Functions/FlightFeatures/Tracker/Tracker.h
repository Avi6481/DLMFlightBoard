#pragma once
#include "Functions/FlightFeatures/FlightTypes.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"

// Follows every flight in or out of the mine: matches aircraft to flights, works out ETAs,
// and builds what the board and the map show.
namespace Features::Flights::Tracker
{
    using TrackPointFn = std::function<void(const std::string& key, const TrackLog& log, Geo::LL p)>;

    void Restore(std::map<std::string, RestoredFlight> done);
    // Called once when a flight lands (or is cancelled) - used for the delay log.
    void OnCompleted(std::function<void(const FlightState&)> fn);
    // Today's flown paths: read back after a restart, and each new point handed out to be saved.
    void RestoreTracks(int dayKey, std::map<std::string, TrackLog> logs);
    void OnTrackPoint(TrackPointFn fn);

    void SetSchedule(const Config::Schedule& sched);
    const Config::Schedule& GetSchedule();
    void SetProviderFlights(std::vector<ProviderFlight> flights);

    void Update(double now, const std::vector<Aircraft>& traffic, bool feedHealthy);
    void Build(double now, const std::vector<Aircraft>& traffic, ViewModel& vm);
    std::vector<FlightEvent> TakeEvents();

    // One line per flight of today, for the --debug overlay.
    std::vector<std::wstring> DebugLines(double now);

    // How often ADS-B needs checking for today's flights at the mine, and why.
    Traffic::Pace AdsbPace(double now, const std::vector<Aircraft>& traffic, std::wstring& why);
}
