#pragma once
#include "Functions/FlightFeatures/FlightTypes.h"

// logs\tracks-<date>.csv: every point the tracker keeps for today's map layer, so a restart
// doesn't wipe the day's lines.
namespace Features::Flights::TrackLogFile
{
    void Append(const std::string& key, const TrackLog& log, Geo::LL p);
    std::map<std::string, TrackLog> Read(const LocalDate& day);
    void Prune(double now); // only today's file is ever read; older ones go after a month
}
