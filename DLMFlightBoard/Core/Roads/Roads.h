#pragma once
// Ontario 511 (511on.ca, free developer key): road conditions, closures and highway cameras for
// the drives home from Timmins, Cochrane, North Bay and Sudbury. Polls well under the API's
// limit of 10 calls a minute: 4 calls every 10 minutes, the camera list twice a day.
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#include "Core/Config/Config.h"

namespace Core::Roads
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
        struct Section
        {
            double Km = 0, MidLat = 0;
            int Level = -1;        // same scale as `level`
            std::wstring Where[2]; // "From Gogama to Timmins" / "De Gogama à Timmins"
        };
        std::vector<Section> Sections; // the 511 sections on the stretch, north to south
        double Km = 0;                 // length of highway inside the stretch, from 511's own geometry
    };

    // A highway camera snapshot (JPEG bytes; the scene decodes it).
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

    class RoadService
    {
    public:
        ~RoadService()
        {
            Stop();
        }
        void Start(const Config::Settings& s);
        void Stop();
        bool FetchOnce(const Config::Settings& s, bool withImages); // synchronous (screenshots)
        RoadSnapshot Snapshot() const;

    private:
        void Run();
        bool FetchRoads(const Config::Settings& s);
        bool FetchCameraList(const Config::Settings& s);
        void FetchImages(size_t max);
        void NextCamera(size_t slot); // mutex_ held: this slot's camera is broken, move to the next one
        void PublishCameras();        // mutex_ held
        Config::Settings m_Cfg;
        mutable std::mutex m_Mutex;
        std::condition_variable m_Cv;
        bool m_Stop = false;
        std::thread m_Thread;
        RoadSnapshot m_Data;
        // Two camera slots per stretch. Each slot has a ranked list of views (the preferred camera
        // first, then the nearest others on the stretch); camList_ holds the view in use per slot.
        std::vector<std::vector<RoadCamera>> m_Slots;
        std::vector<size_t> m_SlotPos;
        std::vector<RoadCamera> m_CamList;           // chosen views, images filled in as they arrive
        std::unordered_set<uint64_t> m_Placeholders; // pictures 511 serves for a camera that's down
        std::unordered_set<int> m_BadCameras;        // down or frozen, until the list is refreshed
        double m_CamListAt = 0;
    };
}
