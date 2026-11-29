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
struct RoadStatus {
    std::wstring name;            // "Timmins – Sudbury"
    std::wstring highways;        // "144" or "11 · 655"
    int level = -1;               // -1 no report, 0 bare and dry, 1 bare and wet, 2 partly snow/ice, 3 snow/ice covered, 4 closed
    std::wstring cond[2];         // worst condition, English / French ("Partly ice covered")
    std::wstring where[2];        // the section it's on ("Gogama to Timmins")
    bool poorVisibility = false;
    bool drifting = false;
    std::wstring incident[2];     // a collision or incident on it right now (511), if any
    struct Section {
        double km = 0, midLat = 0;
        int level = -1;           // same scale as `level`
        std::wstring where[2];    // "From Gogama to Timmins" / "De Gogama à Timmins"
    };
    std::vector<Section> sections;  // the 511 sections on the stretch, north to south
    double km = 0;                  // length of highway inside the stretch, from 511's own geometry
};

// A highway camera snapshot (JPEG bytes; the scene decodes it).
struct RoadCamera {
    int viewId = 0;
    int cameraId = 0;             // 511's camera (one camera has several views)
    int sibling = 0;              // another view of the same camera, to spot 511's "not available" card
    int route = 0;                // index into the routes
    std::wstring location[2];     // "Highway 144 near Smoke Lake" / "Route 144 près du lac Smoke"
    std::wstring direction[2];    // "Looking North" / "Vers le nord"
    std::shared_ptr<const std::string> jpeg;
    double fetched = 0;           // epoch the picture last changed (a frozen camera keeps getting older)
    double polled = 0;            // epoch we last asked 511 for it (refresh order)
    uint64_t hash = 0;            // of the last picture
    bool checked = false;         // compared with its sibling view once
};

// A closure or incident happening now on one of the stretches (for the ticker).
struct RoadAlert {
    int route = 0;
    bool closure = false;         // full closure (otherwise a collision / incident)
    std::wstring text[2];         // "Hwy 69 · Sudbury – Barrie · Closed northbound near Nobel"
};

struct RoadSnapshot {
    std::vector<RoadStatus> routes;
    std::vector<RoadAlert> alerts;    // active right now, worst first
    std::vector<RoadCamera> cameras;  // only the ones with an image
    double updated = 0;               // last good road-condition fetch
    std::wstring error;
};

class RoadService {
public:
    ~RoadService() { Stop(); }
    void Start(const Config::Settings& s);
    void Stop();
    bool FetchOnce(const Config::Settings& s, bool withImages);  // synchronous (screenshots)
    RoadSnapshot Snapshot() const;

private:
    void Run();
    bool FetchRoads(const Config::Settings& s);
    bool FetchCameraList(const Config::Settings& s);
    void FetchImages(size_t max);
    void NextCamera(size_t slot);   // mutex_ held: this slot's camera is broken, move to the next one
    void PublishCameras();          // mutex_ held
    Config::Settings cfg_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::thread thread_;
    RoadSnapshot data_;
    // Two camera slots per stretch. Each slot has a ranked list of views (the preferred camera
    // first, then the nearest others on the stretch); camList_ holds the view in use per slot.
    std::vector<std::vector<RoadCamera>> slots_;
    std::vector<size_t> slotPos_;
    std::vector<RoadCamera> camList_;  // chosen views, images filled in as they arrive
    std::unordered_set<uint64_t> placeholders_;  // pictures 511 serves for a camera that's down
    std::unordered_set<int> badCameras_;         // down or frozen, until the list is refreshed
    double camListAt_ = 0;
};
}
