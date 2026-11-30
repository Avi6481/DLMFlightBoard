#include "Common.hpp"
#include "Conditions.h"
#include "ConditionsInternal.h"

#include "Network/Http.h"
#include "Utils/Json.h"

namespace Features::Roads::Conditions
{
    static uint64_t Fnv1a(const std::string& s)
    {
        uint64_t h = 0xcbf29ce484222325ull;
        for (unsigned char c : s)
            h = (h ^ c) * 0x100000001b3ull;
        return h;
    }

    static bool IsJpeg(const Network::HttpResult& r)
    {
        return r.Ok && r.Body.size() >= 2000 && (unsigned char)r.Body[0] == 0xFF;
    }

    // 511's "Camera view currently not available / La caméra n'est pas disponible présentement" card
    // (50,046 bytes, seen 29 Nov 2026 on every view of Highway 11 near Highway 101). New cards are
    // learnt at run time: two views of one camera returning the same picture.
    static constexpr uint64_t MtoUnavailable = 0xb8b5c2b5573e078dull;

    static constexpr double FrozenSec = 3600; // a camera whose picture hasn't changed in an hour is stuck

    // "HWY 11", "Highway 11", "11 E" -> "11"
    std::string Highway(std::string r)
    {
        r = ToUpperAscii(Trim(r));
        for (const char* p : {"HIGHWAY", "HWY"})
            if (r.rfind(p, 0) == 0)
                r = Trim(r.substr(strlen(p)));
        size_t sp = r.find(' ');
        return sp == std::string::npos ? r : r.substr(0, sp);
    }

    bool FetchCameraList()
    {
        std::wstring base = L"https://511on.ca/api/v2/get/cameras?format=json&key=" + Widen(Config::g_Settings.RoadsKey);
        Json::Value cams[2];
        for (int l = 0; l < 2; ++l)
        {
            Network::HttpResult r = Network::HttpGet(base + (l ? L"&lang=fr" : L"&lang=en"), {}, 60000);
            if (!r.Ok || !Json::Parse(r.Body, cams[l], nullptr) || !cams[l].IsArray())
            {
                if (l == 0)
                    return false;
                cams[1] = cams[0];
            }
        }
        std::map<int, std::wstring> dirFr, locFr;
        for (const auto& c : cams[1].Arr)
            for (const auto& v : c["Views"].Arr)
            {
                dirFr[(int)v["Id"].Num()] = Widen(v["Description"].Str());
                locFr[(int)v["Id"].Num()] = Widen(c["Location"].Str());
            }
        // Two camera slots per stretch, spread along it. Each slot ranks the forward-looking views:
        // the camera at its spot first, then the nearest cameras either side, so a broken camera
        // hands over to its neighbour.
        std::vector<std::vector<RoadCamera>> slots;
        for (size_t ri = 0; ri < Config::g_Settings.RoadRoutes.size(); ++ri)
        {
            const Config::RoadRoute& rt = Config::g_Settings.RoadRoutes[ri];
            std::vector<const Json::Value*> on;
            for (const auto& c : cams[0].Arr)
                if (OnRoute(rt, c["Roadway"].Str()) && InBox(rt, c["Latitude"].Num(), c["Longitude"].Num()))
                    on.push_back(&c);
            std::sort(on.begin(), on.end(), [](auto* a, auto* b)
                      { return (*a)["Latitude"].Num() > (*b)["Latitude"].Num(); });
            std::vector<size_t> spots;
            if (!on.empty())
                spots.push_back(on.size() / 4);
            if (on.size() > 2)
                spots.push_back(on.size() * 3 / 4);
            for (size_t spot : spots)
            {
                std::vector<size_t> byDist(on.size());
                for (size_t i = 0; i < on.size(); ++i)
                    byDist[i] = i;
                std::stable_sort(byDist.begin(), byDist.end(), [&](size_t a, size_t b)
                                 { return std::llabs((long long)a - (long long)spot) < std::llabs((long long)b - (long long)spot); });
                std::vector<RoadCamera> opts;
                for (size_t ci : byDist)
                {
                    const Json::Value& c = *on[ci];
                    const auto& views = c["Views"].Arr;
                    for (const auto& v : views)
                    {
                        std::string d = v["Description"].Str();
                        if (v["Status"].Str() != "Enabled" || d.find("Down") != std::string::npos)
                            continue;
                        RoadCamera rc;
                        rc.ViewId = (int)v["Id"].Num();
                        rc.CameraId = (int)c["Id"].Num();
                        for (const auto& o : views)
                            if ((int)o["Id"].Num() != rc.ViewId)
                            {
                                rc.Sibling = (int)o["Id"].Num();
                                break;
                            }
                        rc.Route = (int)ri;
                        rc.Location[0] = Widen(c["Location"].Str());
                        rc.Location[1] = locFr.count(rc.ViewId) && !locFr[rc.ViewId].empty() ? locFr[rc.ViewId] : rc.Location[0];
                        rc.Direction[0] = Widen(d);
                        rc.Direction[1] = dirFr.count(rc.ViewId) ? dirFr[rc.ViewId] : rc.Direction[0];
                        opts.push_back(rc);
                    }
                }
                if (!opts.empty())
                    slots.push_back(std::move(opts));
            }
        }
        std::lock_guard<std::mutex> lock(g_Mutex);
        std::vector<RoadCamera> old = std::move(g_CamList);
        g_Slots = std::move(slots);
        g_SlotPos.assign(g_Slots.size(), 0);
        g_CamList.clear();
        g_BadCameras.clear(); // give every camera another chance twice a day
        for (const auto& opts : g_Slots)
            g_CamList.push_back(opts.front());
        // two slots never show the same view
        for (size_t i = 0; i < g_CamList.size(); ++i)
            for (size_t j = 0; j < i; ++j)
                if (g_CamList[j].ViewId == g_CamList[i].ViewId)
                    NextCamera(i);
        // keep pictures we already have
        for (auto& c : g_CamList)
            for (const auto& o : old)
                if (o.ViewId == c.ViewId)
                {
                    c.Jpeg = o.Jpeg;
                    c.Fetched = o.Fetched;
                    c.Hash = o.Hash;
                    c.Checked = o.Checked;
                    c.Polled = o.Polled;
                }
        g_CamListAt = AppClock::RealNow();
        PublishCameras();
        return !g_CamList.empty();
    }

    void NextCamera(size_t slot)
    {
        if (slot >= g_Slots.size())
            return;
        const auto& opts = g_Slots[slot];
        for (size_t step = 1; step < opts.size(); ++step)
        {
            size_t p = (g_SlotPos[slot] + step) % opts.size();
            bool taken = g_BadCameras.count(opts[p].CameraId) > 0;
            for (size_t j = 0; j < g_CamList.size() && !taken; ++j)
                if (j != slot && g_CamList[j].ViewId == opts[p].ViewId)
                    taken = true;
            if (taken)
                continue;
            g_SlotPos[slot] = p;
            g_CamList[slot] = opts[p];
            Log(L"511 camera: now showing %s (%s)", g_CamList[slot].Location[0].c_str(), g_CamList[slot].Direction[0].c_str());
            return;
        }
        g_CamList[slot].Jpeg.reset(); // nothing else on this stretch works: no picture for it
    }

    void PublishCameras()
    {
        double now = AppClock::RealNow();
        g_Data.Cameras.clear();
        for (const auto& c : g_CamList)
            if (c.Jpeg && now - c.Fetched < FrozenSec + 600)
                g_Data.Cameras.push_back(c);
    }

    // Refreshes the oldest images first (no key needed for the image URLs).
    void FetchImages(size_t max)
    {
        auto url = [](int view)
        { return L"https://511on.ca/map/Cctv/" + std::to_wstring(view); };
        // Pass 0 refreshes the `max` oldest; later passes fetch the cameras switched in just now.
        for (int pass = 0; pass < 4; ++pass)
        {
            std::vector<int> order;
            {
                std::lock_guard<std::mutex> lock(g_Mutex);
                for (size_t i = 0; i < g_CamList.size(); ++i)
                    if (!g_BadCameras.count(g_CamList[i].CameraId) && (pass == 0 || g_CamList[i].Polled == 0))
                        order.push_back((int)i); // (a stretch with no working camera left is skipped)
                std::sort(order.begin(), order.end(), [&](int a, int b)
                          { return g_CamList[a].Polled < g_CamList[b].Polled; });
                if (order.size() > max)
                    order.resize(max);
            }
            if (order.empty())
                break;
            for (int i : order)
            {
                RoadCamera cam;
                {
                    std::lock_guard<std::mutex> lock(g_Mutex);
                    if (i >= (int)g_CamList.size())
                        break;
                    cam = g_CamList[i];
                }
                Network::HttpResult r = Network::HttpGet(url(cam.ViewId), {}, 30000);
                {
                    std::lock_guard<std::mutex> lock(g_Mutex);
                    if (i < (int)g_CamList.size() && g_CamList[i].ViewId == cam.ViewId)
                        g_CamList[i].Polled = AppClock::RealNow();
                }
                if (!IsJpeg(r))
                    continue; // network trouble: keep the picture we have
                uint64_t h = Fnv1a(r.Body);
                bool down;
                {
                    std::lock_guard<std::mutex> lock(g_Mutex);
                    down = h == MtoUnavailable || g_Placeholders.count(h) > 0;
                }
                // 511 can list a broken camera as "Enabled" and serve the same card for all its views.
                bool learnt = false;
                if (!down && !cam.Checked && cam.Sibling)
                {
                    Network::HttpResult r2 = Network::HttpGet(url(cam.Sibling), {}, 30000);
                    learnt = down = IsJpeg(r2) && Fnv1a(r2.Body) == h;
                }
                double now = AppClock::RealNow();
                std::lock_guard<std::mutex> lock(g_Mutex);
                if (i >= (int)g_CamList.size() || g_CamList[i].ViewId != cam.ViewId)
                    continue; // list replaced meanwhile
                RoadCamera& c = g_CamList[i];
                bool frozen = !down && h == c.Hash && c.Fetched > 0 && now - c.Fetched > FrozenSec;
                if (down || frozen)
                {
                    if (learnt)
                        g_Placeholders.insert(h);
                    Log(L"511 camera %s (%s) %s - switching", c.Location[0].c_str(), c.Direction[0].c_str(),
                        down ? L"is down" : L"hasn't updated in an hour");
                    g_BadCameras.insert(c.CameraId);
                    NextCamera((size_t)i);
                    continue;
                }
                c.Checked = true;
                if (h != c.Hash)
                { // an unchanged picture keeps its age, so a stuck camera shows "x min ago"
                    c.Jpeg = std::make_shared<const std::string>(std::move(r.Body));
                    c.Fetched = now;
                    c.Hash = h;
                }
                PublishCameras();
            }
        }
        std::lock_guard<std::mutex> lock(g_Mutex);
        PublishCameras();
    }
}
