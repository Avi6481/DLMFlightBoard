#pragma once

namespace Main
{
    // What the command line asked for.
    struct Options
    {
        bool Demo = false;       // --demo: replay a recorded day
        int DemoAt = -1;         // --demo-at HH:MM: where the replay starts
        bool Windowed = false;   // --windowed
        bool Debug = false;      // --debug: what the board is doing, drawn on screen
        int Monitor = -1;        // --monitor N
        bool Software = false;   // --software: no GPU (what a VM without graphics does anyway)
        std::wstring ConfigDir;  // --config DIR
        std::wstring Screenshot; // --screenshot FILE.png: draw one picture and quit
        UINT ShotWidth = 1920;   // --size WxH (also sizes a --windowed window)
        UINT ShotHeight = 1080;
        bool SizeSet = false;
        double AtMinutes = 0;   // --at MINUTES: shift the clock
        std::wstring AeroFile;  // --aeroapi-file FILE: a saved AeroAPI response instead of calling the API
        std::wstring RoadsFile; // --roads-file DIR: saved 511 data (testing layouts)
    };

    extern Options g_Options;

    void ParseOptions();
}
