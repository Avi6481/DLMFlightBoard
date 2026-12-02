#pragma once

namespace Features::Roads
{
    // One stretch of highway as the board shows it.
    struct RoadStatus
    {
        std::wstring Name;     // "Timmins – Sudbury"
        std::wstring Highways; // "144" or "11 · 655"
        int Level = -1;        // -1 no report, 0 bare and dry, 1 bare and wet, 2 partly snow/ice, 3 snow/ice covered, 4 closed
        std::wstring Cond[2];  // worst condition, English / French ("Partly ice covered")
        std::wstring Where[2]; // the section it's on ("Gogama to Timmins")
        bool PoorVisibility = false;
        bool Drifting = false;
        std::wstring Incident[2]; // a collision or incident on it right now (511), if any
        std::wstring EventDescription[2]; // full 511 text for the incident or closure shown on this stretch
        struct Section
        {
            double Km = 0, MidLat = 0;
            int Level = -1;        // same scale as `Level`
            std::wstring Where[2]; // "From Gogama to Timmins" / "De Gogama à Timmins"
        };
        std::vector<Section> Sections; // the 511 sections on the stretch, north to south
        double Km = 0;                 // length of highway inside the stretch, from 511's own geometry
    };

    // A highway camera snapshot (JPEG bytes; the roads view decodes it).
    struct RoadCamera
    {
        int ViewId = 0;
        int CameraId = 0;          // 511's camera (one camera has several views)
        int Sibling = 0;           // another view of the same camera, to spot 511's "not available" card
        int Route = 0;             // index into the routes
        std::wstring Location[2];  // "Highway 144 near Smoke Lake" / "Route 144 près du lac Smoke"
        std::wstring Direction[2]; // "Looking North" / "Vers le nord"
        std::shared_ptr<const std::string> Jpeg;
        double Fetched = 0;   // epoch the picture last changed (a frozen camera keeps getting older)
        double Polled = 0;    // epoch we last asked 511 for it (refresh order)
        uint64_t Hash = 0;    // of the last picture
        bool Checked = false; // compared with its sibling view once
    };

    // A closure or incident happening now on one of the stretches (for the ticker).
    struct RoadAlert
    {
        int Route = 0;
        bool Closure = false; // full closure (otherwise a collision / incident)
        std::wstring Text[2]; // "Hwy 69 · Sudbury – Barrie · Closed northbound near Nobel"
    };

    struct RoadSnapshot
    {
        std::vector<RoadStatus> Routes;
        std::vector<RoadAlert> Alerts;   // active right now, worst first
        std::vector<RoadCamera> Cameras; // only the ones with an image
        double Updated = 0;              // last good road-condition fetch
        std::wstring Error;
    };
}
