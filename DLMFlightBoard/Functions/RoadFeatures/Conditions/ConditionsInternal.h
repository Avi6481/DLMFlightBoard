#pragma once
// Shared by Conditions.cpp, RoadReports.cpp and RoadCameras.cpp only.
#include "Conditions.h"
#include "FileManager/Settings.h"

namespace Features::Roads::Conditions
{
    extern std::mutex g_Mutex;
    extern RoadSnapshot g_Data;
    // Two camera slots per stretch. Each slot has a ranked list of views (the preferred camera
    // first, then the nearest others on the stretch); g_CamList holds the view in use per slot.
    extern std::vector<std::vector<RoadCamera>> g_Slots;
    extern std::vector<size_t> g_SlotPos;
    extern std::vector<RoadCamera> g_CamList;           // chosen views, images filled in as they arrive
    extern std::unordered_set<uint64_t> g_Placeholders; // pictures 511 serves for a camera that's down
    extern std::unordered_set<int> g_BadCameras;        // down or frozen, until the list is refreshed
    extern double g_CamListAt;

    // RoadReports.cpp
    bool InBox(const Config::RoadRoute& rt, double lat, double lon);
    bool OnRoute(const Config::RoadRoute& rt, const std::string& roadway);
    bool FetchRoads();

    // RoadCameras.cpp
    std::string Highway(std::string r);
    bool FetchCameraList();
    void FetchImages(size_t max);
    void NextCamera(size_t slot); // g_Mutex held: this slot's camera is broken, move to the next one
    void PublishCameras();        // g_Mutex held
}
