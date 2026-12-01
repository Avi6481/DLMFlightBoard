#pragma once

// Every data source behind the board, started, ticked and stopped from one place.
namespace Features
{
    void Start(const std::wstring& configDir, bool screenshot);
    void FetchOnce(double now); // --screenshot: ask every source once and wait for the answers
    void Tick(double now);      // main thread, every frame: refreshes what the views read
    void Stop();

    extern std::wstring g_PaceWhy; // why ADS-B runs at its current pace (debug overlay)
}
