#pragma once

namespace Features::Weather
{
    // NOAA SWPC 3-day planetary K-index forecast (services.swpc.noaa.gov, free, no key).
    struct KpBin
    {
        double T = 0; // start of the 3-hour bin, UTC epoch
        double Kp = 0;
        bool Predicted = false;
    };

    // What the board says about the northern lights for one place.
    struct AuroraOutlook
    {
        int Level = 0;    // 0 nothing to say, 1 possible low in the north, 2 good chance, 3 likely overhead
        double Kp = 0;    // strongest Kp in the dark hours
        double Best = 0;  // start of the strongest 3-hour window
        bool Now = false; // it is dark and the current window already qualifies
        bool ShowBest = false;
    };
}

// Northern lights at the mine for the night ahead.
namespace Features::Weather::Aurora
{
    void Start();
    void Stop();
    bool FetchOnce();
    void Refresh();
    void Tick(double now);

    // Thresholds suit ~59 deg geomagnetic latitude (Detour Lake, Timmins): Kp 3 shows low on the
    // northern horizon, Kp 4 well up the sky, Kp 5+ overhead. Clouds can still hide it.
    AuroraOutlook For(const std::vector<KpBin>& bins, double now, Geo::LL where, double minKp);
    AuroraOutlook Current(double now);               // at the mine; Level 0 when switched off
    std::wstring Text(const AuroraOutlook& outlook); // "Good chance tonight  ·  Kp 4  ·  best around 22:00"
}
