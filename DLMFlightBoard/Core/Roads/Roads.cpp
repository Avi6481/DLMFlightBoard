#include "Core/Roads/Roads.h"

#include <algorithm>
#include <cstdlib>
#include <map>

#include "Core/Common/Common.h"
#include "Core/Common/Geo.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Roads
{

namespace {

// Google encoded polyline -> points.
std::vector<Geo::LL> DecodePolyline(const std::string& s) {
    std::vector<Geo::LL> pts;
    size_t i = 0;
    long lat = 0, lon = 0;
    while (i < s.size()) {
        long v[2] = {0, 0};
        for (int k = 0; k < 2; ++k) {
            int shift = 0;
            long res = 0, b = 0;
            do {
                if (i >= s.size()) return pts;
                b = (long)s[i++] - 63;
                res |= (b & 0x1f) << shift;
                shift += 5;
            } while (b >= 0x20);
            v[k] = (res & 1) ? ~(res >> 1) : (res >> 1);
        }
        lat += v[0];
        lon += v[1];
        pts.push_back({lat / 1e5, lon / 1e5});
    }
    return pts;
}

uint64_t Fnv1a(const std::string& s) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (unsigned char c : s) h = (h ^ c) * 0x100000001b3ull;
    return h;
}

bool IsJpeg(const Network::HttpResult& r) {
    return r.ok && r.body.size() >= 2000 && (unsigned char)r.body[0] == 0xFF;
}

// 511's "Camera view currently not available / La caméra n'est pas disponible présentement" card
// (50,046 bytes, seen 29 Nov 2026 on every view of Highway 11 near Highway 101). New cards are
// learnt at run time: two views of one camera returning the same picture.
constexpr uint64_t kMtoUnavailable = 0xb8b5c2b5573e078dull;

constexpr double kFrozenSec = 3600;  // a camera whose picture hasn't changed in an hour is stuck

// "HWY 11", "Highway 11", "11 E" -> "11"
std::string Highway(std::string r) {
    r = ToUpperAscii(Trim(r));
    for (const char* p : {"HIGHWAY", "HWY"})
        if (r.rfind(p, 0) == 0) r = Trim(r.substr(strlen(p)));
    size_t sp = r.find(' ');
    return sp == std::string::npos ? r : r.substr(0, sp);
}

bool InBox(const Config::RoadRoute& rt, double lat, double lon) {
    return lat >= rt.box[0] && lat <= rt.box[2] && lon >= rt.box[1] && lon <= rt.box[3];
}

bool OnRoute(const Config::RoadRoute& rt, const std::string& roadway) {
    std::string h = Highway(roadway);
    return std::find(rt.highways.begin(), rt.highways.end(), h) != rt.highways.end();
}

// How bad a reported condition is (English text from the feed).
int Severity(const std::string& c) {
    std::string s;
    for (char ch : c) s += (char)tolower((unsigned char)ch);
    if (s.empty() || s.find("no report") != std::string::npos) return -1;
    if (s.find("closed") != std::string::npos) return 4;
    bool wintry = s.find("snow") != std::string::npos || s.find("ice") != std::string::npos ||
                  s.find("icy") != std::string::npos || s.find("slush") != std::string::npos;
    if (wintry) return s.find("partly") != std::string::npos ? 2 : 3;
    if (s.find("wet") != std::string::npos) return 1;
    if (s.find("dry") != std::string::npos) return 0;
    return 1;
}

// 511 event text is long ("Daily Engineering Investigation on HWY 400 Northbound between ...").
// The first sentence, capped, is enough for a line on the board.
std::wstring ShortEvent(std::wstring s) {
    size_t dot = s.find(L". ");
    if (dot != std::wstring::npos) s = s.substr(0, dot);
    while (!s.empty() && (s.back() == L'.' || s.back() == L' ')) s.pop_back();
    if (s.size() > 140) s = s.substr(0, 137) + L"…";
    return s;
}

void DirectionText(const std::string& d, const wchar_t* out[2]) {
    std::string u = ToUpperAscii(d);
    if (u.rfind("NORTH", 0) == 0) { out[0] = L"northbound"; out[1] = L"direction nord"; }
    else if (u.rfind("SOUTH", 0) == 0) { out[0] = L"southbound"; out[1] = L"direction sud"; }
    else if (u.rfind("EAST", 0) == 0) { out[0] = L"eastbound"; out[1] = L"direction est"; }
    else if (u.rfind("WEST", 0) == 0) { out[0] = L"westbound"; out[1] = L"direction ouest"; }
    else if (u.find("BOTH") != std::string::npos || u.find("ALL") != std::string::npos) { out[0] = L"both ways"; out[1] = L"dans les deux sens"; }
}

std::wstring Shorten(std::wstring s) {
    // "Bare and dry road" reads fine as "Bare and dry"; keep the feed's wording otherwise.
    for (const wchar_t* tail : {L" road", L" Road"}) {
        size_t n = wcslen(tail);
        if (s.size() > n && s.compare(s.size() - n, n, tail) == 0) s.erase(s.size() - n);
    }
    return s;
}

}  // namespace

void RoadService::Start(const Config::Settings& s) {
    Stop();
    cfg_ = s;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    if (!s.roadsEnabled || s.roadsKey.empty() || s.roadRoutes.empty()) return;
    thread_ = std::thread(&RoadService::Run, this);
}

void RoadService::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

RoadSnapshot RoadService::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}

bool RoadService::FetchOnce(const Config::Settings& s, bool withImages) {
    cfg_ = s;
    if (!s.roadsEnabled || s.roadsKey.empty() || s.roadRoutes.empty()) return false;
    bool ok = FetchRoads(s);
    if (s.roadCameras && withImages && FetchCameraList(s)) FetchImages(64);
    return ok;
}

bool RoadService::FetchRoads(const Config::Settings& s) {
    std::wstring base = L"https://511on.ca/api/v2/get/";
    std::wstring key = L"?format=json&key=" + Widen(s.roadsKey);
    Json::Value rc[2], ev[2];
    const wchar_t* langs[2] = {L"&lang=en", L"&lang=fr"};
    for (int l = 0; l < 2; ++l) {
        Network::HttpResult r;
        if (!s.roadsTestDir.empty()) {  // saved responses: roadconditions[_fr].json, event[_fr].json
            std::wstring dir = s.roadsTestDir + L"\\";
            r.ok = ReadFileUtf8(dir + (l ? L"roadconditions_fr.json" : L"roadconditions.json"), r.body);
            Network::HttpResult e;
            e.ok = ReadFileUtf8(dir + (l ? L"event_fr.json" : L"event.json"), e.body) ||
                   ReadFileUtf8(dir + L"event.json", e.body);
            if (!r.ok || !Json::Parse(r.body, rc[l], nullptr) || !rc[l].isArray()) return false;
            if (e.ok) Json::Parse(e.body, ev[l], nullptr);
            continue;
        }
        r = Network::HttpGet(base + L"roadconditions" + key + langs[l], {}, 60000);
        if (!r.ok || !Json::Parse(r.body, rc[l], nullptr) || !rc[l].isArray()) {
            std::lock_guard<std::mutex> lock(mutex_);
            data_.error = r.ok ? L"bad road data" : (r.status == 400 ? L"511 key not accepted" : r.error);
            Log(L"roads: %s", data_.error.c_str());
            return false;
        }
        Network::HttpResult e = Network::HttpGet(base + L"event" + key + langs[l], {}, 60000);
        if (e.ok) Json::Parse(e.body, ev[l], nullptr);
    }
    // French text for the same section: matched on the section's polyline.
    std::map<std::string, const Json::Value*> fr;
    for (const auto& r : rc[1].arr) fr[r["EncodedPolyline"].str()] = &r;
    std::map<long long, const Json::Value*> evFr;
    for (const auto& e : ev[1].arr) evFr[(long long)e["ID"].num()] = &e;

    std::vector<RoadStatus> out;
    std::vector<std::pair<long long, RoadAlert>> alerts;
    for (const auto& rt : s.roadRoutes) {
        RoadStatus st;
        st.name = rt.name;
        for (size_t i = 0; i < rt.highways.size(); ++i) st.highways += (i ? L" · " : L"") + Widen(rt.highways[i]);
        int worstSeen = -2;
        for (const auto& r : rc[0].arr) {
            if (!OnRoute(rt, r["RoadwayName"].str())) continue;
            auto pts = DecodePolyline(r["EncodedPolyline"].str());
            // A section counts only if a real share of it lies on the stretch: one that merely
            // touches the edge (Hwy 11 "Highway 655 to Moonbeam", heading away from Timmins) doesn't.
            double allKm = 0, boxKm = 0;
            for (size_t k = 1; k < pts.size(); ++k) {
                double d = Geo::DistNm(pts[k - 1], pts[k]) * 1.852;
                allKm += d;
                if (InBox(rt, pts[k - 1].lat, pts[k - 1].lon) && InBox(rt, pts[k].lat, pts[k].lon)) boxKm += d;
            }
            if (boxKm < 2 || (boxKm < 0.3 * allKm && boxKm < 20)) continue;
            const Json::Value& conds = r["Condition"];
            RoadStatus::Section sec;
            double latSum = 0;
            // Some sections are drawn with both carriageways (and old alignments) in one line, so
            // their line is 2-3x the road. A road is rarely 1.2x longer than end-to-end, so cap there.
            double inKm = 0;
            const Geo::LL *inFirst = nullptr, *inLast = nullptr;
            for (size_t k = 0; k < pts.size(); ++k) {
                latSum += pts[k].lat;
                bool in = InBox(rt, pts[k].lat, pts[k].lon);
                if (in) {
                    if (!inFirst) inFirst = &pts[k];
                    inLast = &pts[k];
                }
                if (!k) continue;
                double d = Geo::DistNm(pts[k - 1], pts[k]) * 1.852;
                sec.km += d;
                if (in && InBox(rt, pts[k - 1].lat, pts[k - 1].lon)) inKm += d;
            }
            if (pts.size() > 1) sec.km = std::min(sec.km, 1.2 * Geo::DistNm(pts.front(), pts.back()) * 1.852 + 0.5);
            if (inFirst && inLast) inKm = std::min(inKm, 1.2 * Geo::DistNm(*inFirst, *inLast) * 1.852 + 0.5);
            st.km += inKm;
            sec.midLat = pts.empty() ? 0 : latSum / pts.size();
            for (size_t i = 0; i < conds.size(); ++i) sec.level = std::max(sec.level, Severity(conds[i].str()));
            sec.where[0] = Widen(r["LocationDescription"].str());
            {
                auto itFr = fr.find(r["EncodedPolyline"].str());
                sec.where[1] = itFr != fr.end() ? Widen((*itFr->second)["LocationDescription"].str()) : sec.where[0];
            }
            if (sec.km > 0) st.sections.push_back(sec);
            for (size_t i = 0; i < conds.size(); ++i) {
                int sev = Severity(conds[i].str());
                if (sev <= worstSeen) continue;
                worstSeen = sev;
                st.cond[0] = Shorten(Widen(conds[i].str()));
                st.where[0] = Widen(r["LocationDescription"].str());
                auto it = fr.find(r["EncodedPolyline"].str());
                const Json::Value* f = it == fr.end() ? nullptr : it->second;
                st.cond[1] = f && i < (*f)["Condition"].size() ? Shorten(Widen((*f)["Condition"][i].str())) : st.cond[0];
                st.where[1] = f ? Widen((*f)["LocationDescription"].str()) : st.where[0];
            }
            std::string vis = ToUpperAscii(r["Visibility"].str());
            if (vis == "POOR" || vis == "FAIR") st.poorVisibility = true;
            if (ToUpperAscii(r["Drifting"].str()) == "YES") st.drifting = true;
        }
        st.level = std::max(-1, worstSeen);
        // Every stretch is named north end first ("Cochrane – Timmins"), so north to south reads
        // left to right on the strip.
        std::sort(st.sections.begin(), st.sections.end(), [](const auto& a, const auto& b) { return a.midLat > b.midLat; });
        // Closures and incidents happening right now (511 also lists planned ones days ahead).
        // Road data is live even in the demo replay, so this uses real time.
        double realNow = AppClock::RealNow();
        for (const auto& e : ev[0].arr) {
            if (!OnRoute(rt, e["RoadwayName"].str()) || !InBox(rt, e["Latitude"].num(), e["Longitude"].num())) continue;
            double start = e["StartDate"].num(0), end = e["PlannedEndDate"].num(0);
            if (start > realNow + 60 || (end > 0 && realNow > end)) continue;
            std::string type = e["EventType"].str(), desc = e["Description"].str();
            bool closure = e["IsFullClosure"].boolean() && desc.find("ramp") == std::string::npos;
            bool incident = type == "accidentsAndIncidents";
            if (!closure && !incident) continue;  // lane work and shoulder closures are noise here
            long long id = (long long)e["ID"].num();
            if (std::any_of(alerts.begin(), alerts.end(), [&](const auto& a) { return a.first == id; })) continue;
            auto it = evFr.find(id);
            std::wstring text[2] = {ShortEvent(Widen(desc)),
                                    ShortEvent(it != evFr.end() ? Widen((*it->second)["Description"].str()) : Widen(desc))};
            const wchar_t* dir[2] = {L"", L""};
            DirectionText(e["DirectionOfTravel"].str(), dir);
            if (closure && st.level < 4) {
                // A full closure outranks any surface report.
                st.level = 4;
                st.cond[0] = std::wstring(L"Closed") + (*dir[0] ? L" " : L"") + dir[0];
                st.cond[1] = std::wstring(L"Fermée") + (*dir[1] ? L" " : L"") + dir[1];
                st.where[0] = text[0];
                st.where[1] = text[1];
            }
            if (incident && st.incident[0].empty()) {
                st.incident[0] = text[0];
                st.incident[1] = text[1];
            }
            RoadAlert a;
            a.route = (int)(&rt - &s.roadRoutes[0]);
            a.closure = closure;
            for (int l = 0; l < 2; ++l) a.text[l] = (l ? L"Rte " : L"Hwy ") + st.highways + L"  ·  " + rt.name + L"  ·  " + text[l];
            alerts.push_back({id, a});
        }
        out.push_back(st);
    }
    std::stable_sort(alerts.begin(), alerts.end(), [](const auto& x, const auto& y) { return x.second.closure > y.second.closure; });
    std::lock_guard<std::mutex> lock(mutex_);
    data_.alerts.clear();
    for (auto& a : alerts) data_.alerts.push_back(a.second);
    data_.routes = std::move(out);
    data_.updated = AppClock::Now();
    data_.error.clear();
    return true;
}

bool RoadService::FetchCameraList(const Config::Settings& s) {
    std::wstring base = L"https://511on.ca/api/v2/get/cameras?format=json&key=" + Widen(s.roadsKey);
    Json::Value cams[2];
    for (int l = 0; l < 2; ++l) {
        Network::HttpResult r = Network::HttpGet(base + (l ? L"&lang=fr" : L"&lang=en"), {}, 60000);
        if (!r.ok || !Json::Parse(r.body, cams[l], nullptr) || !cams[l].isArray()) {
            if (l == 0) return false;
            cams[1] = cams[0];
        }
    }
    std::map<int, std::wstring> dirFr, locFr;
    for (const auto& c : cams[1].arr)
        for (const auto& v : c["Views"].arr) {
            dirFr[(int)v["Id"].num()] = Widen(v["Description"].str());
            locFr[(int)v["Id"].num()] = Widen(c["Location"].str());
        }
    // Two camera slots per stretch, spread along it. Each slot ranks the forward-looking views:
    // the camera at its spot first, then the nearest cameras either side, so a broken camera
    // hands over to its neighbour.
    std::vector<std::vector<RoadCamera>> slots;
    for (size_t ri = 0; ri < s.roadRoutes.size(); ++ri) {
        const Config::RoadRoute& rt = s.roadRoutes[ri];
        std::vector<const Json::Value*> on;
        for (const auto& c : cams[0].arr)
            if (OnRoute(rt, c["Roadway"].str()) && InBox(rt, c["Latitude"].num(), c["Longitude"].num())) on.push_back(&c);
        std::sort(on.begin(), on.end(), [](auto* a, auto* b) { return (*a)["Latitude"].num() > (*b)["Latitude"].num(); });
        std::vector<size_t> spots;
        if (!on.empty()) spots.push_back(on.size() / 4);
        if (on.size() > 2) spots.push_back(on.size() * 3 / 4);
        for (size_t spot : spots) {
            std::vector<size_t> byDist(on.size());
            for (size_t i = 0; i < on.size(); ++i) byDist[i] = i;
            std::stable_sort(byDist.begin(), byDist.end(), [&](size_t a, size_t b) {
                return std::llabs((long long)a - (long long)spot) < std::llabs((long long)b - (long long)spot);
            });
            std::vector<RoadCamera> opts;
            for (size_t ci : byDist) {
                const Json::Value& c = *on[ci];
                const auto& views = c["Views"].arr;
                for (const auto& v : views) {
                    std::string d = v["Description"].str();
                    if (v["Status"].str() != "Enabled" || d.find("Down") != std::string::npos) continue;
                    RoadCamera rc;
                    rc.viewId = (int)v["Id"].num();
                    rc.cameraId = (int)c["Id"].num();
                    for (const auto& o : views)
                        if ((int)o["Id"].num() != rc.viewId) {
                            rc.sibling = (int)o["Id"].num();
                            break;
                        }
                    rc.route = (int)ri;
                    rc.location[0] = Widen(c["Location"].str());
                    rc.location[1] = locFr.count(rc.viewId) && !locFr[rc.viewId].empty() ? locFr[rc.viewId] : rc.location[0];
                    rc.direction[0] = Widen(d);
                    rc.direction[1] = dirFr.count(rc.viewId) ? dirFr[rc.viewId] : rc.direction[0];
                    opts.push_back(rc);
                }
            }
            if (!opts.empty()) slots.push_back(std::move(opts));
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<RoadCamera> old = std::move(camList_);
    slots_ = std::move(slots);
    slotPos_.assign(slots_.size(), 0);
    camList_.clear();
    badCameras_.clear();  // give every camera another chance twice a day
    for (const auto& opts : slots_) camList_.push_back(opts.front());
    // two slots never show the same view
    for (size_t i = 0; i < camList_.size(); ++i)
        for (size_t j = 0; j < i; ++j)
            if (camList_[j].viewId == camList_[i].viewId) NextCamera(i);
    // keep pictures we already have
    for (auto& c : camList_)
        for (const auto& o : old)
            if (o.viewId == c.viewId) {
                c.jpeg = o.jpeg;
                c.fetched = o.fetched;
                c.hash = o.hash;
                c.checked = o.checked;
                c.polled = o.polled;
            }
    camListAt_ = AppClock::RealNow();
    PublishCameras();
    return !camList_.empty();
}

void RoadService::NextCamera(size_t slot) {
    if (slot >= slots_.size()) return;
    const auto& opts = slots_[slot];
    for (size_t step = 1; step < opts.size(); ++step) {
        size_t p = (slotPos_[slot] + step) % opts.size();
        bool taken = badCameras_.count(opts[p].cameraId) > 0;
        for (size_t j = 0; j < camList_.size() && !taken; ++j)
            if (j != slot && camList_[j].viewId == opts[p].viewId) taken = true;
        if (taken) continue;
        slotPos_[slot] = p;
        camList_[slot] = opts[p];
        Log(L"511 camera: now showing %s (%s)", camList_[slot].location[0].c_str(), camList_[slot].direction[0].c_str());
        return;
    }
    camList_[slot].jpeg.reset();  // nothing else on this stretch works: no picture for it
}

void RoadService::PublishCameras() {
    double now = AppClock::RealNow();
    data_.cameras.clear();
    for (const auto& c : camList_)
        if (c.jpeg && now - c.fetched < kFrozenSec + 600) data_.cameras.push_back(c);
}

// Refreshes the oldest images first (no key needed for the image URLs).
void RoadService::FetchImages(size_t max) {
    auto url = [](int view) { return L"https://511on.ca/map/Cctv/" + std::to_wstring(view); };
    // Pass 0 refreshes the `max` oldest; later passes fetch the cameras switched in just now.
    for (int pass = 0; pass < 4; ++pass) {
    std::vector<int> order;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (size_t i = 0; i < camList_.size(); ++i)
            if (!badCameras_.count(camList_[i].cameraId) && (pass == 0 || camList_[i].polled == 0))
                order.push_back((int)i);  // (a stretch with no working camera left is skipped)
        std::sort(order.begin(), order.end(), [&](int a, int b) { return camList_[a].polled < camList_[b].polled; });
        if (order.size() > max) order.resize(max);
    }
    if (order.empty()) break;
    for (int i : order) {
        RoadCamera cam;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (i >= (int)camList_.size()) break;
            cam = camList_[i];
        }
        Network::HttpResult r = Network::HttpGet(url(cam.viewId), {}, 30000);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (i < (int)camList_.size() && camList_[i].viewId == cam.viewId) camList_[i].polled = AppClock::RealNow();
        }
        if (!IsJpeg(r)) continue;  // network trouble: keep the picture we have
        uint64_t h = Fnv1a(r.body);
        bool down;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            down = h == kMtoUnavailable || placeholders_.count(h) > 0;
        }
        // 511 can list a broken camera as "Enabled" and serve the same card for all its views.
        bool learnt = false;
        if (!down && !cam.checked && cam.sibling) {
            Network::HttpResult r2 = Network::HttpGet(url(cam.sibling), {}, 30000);
            learnt = down = IsJpeg(r2) && Fnv1a(r2.body) == h;
        }
        double now = AppClock::RealNow();
        std::lock_guard<std::mutex> lock(mutex_);
        if (i >= (int)camList_.size() || camList_[i].viewId != cam.viewId) continue;  // list replaced meanwhile
        RoadCamera& c = camList_[i];
        bool frozen = !down && h == c.hash && c.fetched > 0 && now - c.fetched > kFrozenSec;
        if (down || frozen) {
            if (learnt) placeholders_.insert(h);
            Log(L"511 camera %s (%s) %s - switching", c.location[0].c_str(), c.direction[0].c_str(),
                down ? L"is down" : L"hasn't updated in an hour");
            badCameras_.insert(c.cameraId);
            NextCamera((size_t)i);
            continue;
        }
        c.checked = true;
        if (h != c.hash) {  // an unchanged picture keeps its age, so a stuck camera shows "x min ago"
            c.jpeg = std::make_shared<const std::string>(std::move(r.body));
            c.fetched = now;
            c.hash = h;
        }
        PublishCameras();
    }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    PublishCameras();
}

void RoadService::Run() {
    double nextRoads = 0, nextImages = 0;
    for (;;) {
        double now = AppClock::RealNow();
        if (now >= nextRoads) nextRoads = now + (FetchRoads(cfg_) ? 600 : 120);
        if (cfg_.roadCameras) {
            if (now - camListAt_ > 12 * 3600) FetchCameraList(cfg_);
            if (now >= nextImages) {
                FetchImages(4);  // a few at a time, so every image is a few minutes old at most
                nextImages = now + 60;
            }
        }
        std::unique_lock<std::mutex> lock(mutex_);
        if (cv_.wait_for(lock, std::chrono::seconds(20), [this] { return stop_; })) return;
    }
}
}
