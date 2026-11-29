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
    // Google encoded polyline -> points.
    static std::vector<Geo::LL> DecodePolyline(const std::string& s)
    {
        std::vector<Geo::LL> pts;
        size_t i = 0;
        long lat = 0, lon = 0;
        while (i < s.size())
        {
            long v[2] = {0, 0};
            for (int k = 0; k < 2; ++k)
            {
                int shift = 0;
                long res = 0, b = 0;
                do
                {
                    if (i >= s.size())
                        return pts;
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
    static std::string Highway(std::string r)
    {
        r = ToUpperAscii(Trim(r));
        for (const char* p : {"HIGHWAY", "HWY"})
            if (r.rfind(p, 0) == 0)
                r = Trim(r.substr(strlen(p)));
        size_t sp = r.find(' ');
        return sp == std::string::npos ? r : r.substr(0, sp);
    }

    static bool InBox(const Config::RoadRoute& rt, double lat, double lon)
    {
        return lat >= rt.Box[0] && lat <= rt.Box[2] && lon >= rt.Box[1] && lon <= rt.Box[3];
    }

    static bool OnRoute(const Config::RoadRoute& rt, const std::string& roadway)
    {
        std::string h = Highway(roadway);
        return std::find(rt.Highways.begin(), rt.Highways.end(), h) != rt.Highways.end();
    }

    // How bad a reported condition is (English text from the feed).
    static int Severity(const std::string& c)
    {
        std::string s;
        for (char ch : c)
            s += (char)tolower((unsigned char)ch);
        if (s.empty() || s.find("no report") != std::string::npos)
            return -1;
        if (s.find("closed") != std::string::npos)
            return 4;
        bool wintry = s.find("snow") != std::string::npos || s.find("ice") != std::string::npos ||
                      s.find("icy") != std::string::npos || s.find("slush") != std::string::npos;
        if (wintry)
            return s.find("partly") != std::string::npos ? 2 : 3;
        if (s.find("wet") != std::string::npos)
            return 1;
        if (s.find("dry") != std::string::npos)
            return 0;
        return 1;
    }

    // 511 event text is long ("Daily Engineering Investigation on HWY 400 Northbound between ...").
    // The first sentence, capped, is enough for a line on the board.
    static std::wstring ShortEvent(std::wstring s)
    {
        size_t dot = s.find(L". ");
        if (dot != std::wstring::npos)
            s = s.substr(0, dot);
        while (!s.empty() && (s.back() == L'.' || s.back() == L' '))
            s.pop_back();
        if (s.size() > 140)
            s = s.substr(0, 137) + L"…";
        return s;
    }

    static void DirectionText(const std::string& d, const wchar_t* out[2])
    {
        std::string u = ToUpperAscii(d);
        if (u.rfind("NORTH", 0) == 0)
        {
            out[0] = L"northbound";
            out[1] = L"direction nord";
        }
        else if (u.rfind("SOUTH", 0) == 0)
        {
            out[0] = L"southbound";
            out[1] = L"direction sud";
        }
        else if (u.rfind("EAST", 0) == 0)
        {
            out[0] = L"eastbound";
            out[1] = L"direction est";
        }
        else if (u.rfind("WEST", 0) == 0)
        {
            out[0] = L"westbound";
            out[1] = L"direction ouest";
        }
        else if (u.find("BOTH") != std::string::npos || u.find("ALL") != std::string::npos)
        {
            out[0] = L"both ways";
            out[1] = L"dans les deux sens";
        }
    }

    static std::wstring Shorten(std::wstring s)
    {
        // "Bare and dry road" reads fine as "Bare and dry"; keep the feed's wording otherwise.
        for (const wchar_t* tail : {L" road", L" Road"})
        {
            size_t n = wcslen(tail);
            if (s.size() > n && s.compare(s.size() - n, n, tail) == 0)
                s.erase(s.size() - n);
        }
        return s;
    }

    void RoadService::Start(const Config::Settings& s)
    {
        Stop();
        m_Cfg = s;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
        }
        if (!s.RoadsEnabled || s.RoadsKey.empty() || s.RoadRoutes.empty())
            return;
        m_Thread = std::thread(&RoadService::Run, this);
    }

    void RoadService::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if (m_Thread.joinable())
            m_Thread.join();
    }

    RoadSnapshot RoadService::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Data;
    }

    bool RoadService::FetchOnce(const Config::Settings& s, bool withImages)
    {
        m_Cfg = s;
        if (!s.RoadsEnabled || s.RoadsKey.empty() || s.RoadRoutes.empty())
            return false;
        bool ok = FetchRoads(s);
        if (s.RoadCameras && withImages && FetchCameraList(s))
            FetchImages(64);
        return ok;
    }

    bool RoadService::FetchRoads(const Config::Settings& s)
    {
        std::wstring base = L"https://511on.ca/api/v2/get/";
        std::wstring key = L"?format=json&key=" + Widen(s.RoadsKey);
        Json::Value rc[2], ev[2];
        const wchar_t* langs[2] = {L"&lang=en", L"&lang=fr"};
        for (int l = 0; l < 2; ++l)
        {
            Network::HttpResult r;
            if (!s.RoadsTestDir.empty())
            { // saved responses: roadconditions[_fr].json, event[_fr].json
                std::wstring dir = s.RoadsTestDir + L"\\";
                r.Ok = ReadFileUtf8(dir + (l ? L"roadconditions_fr.json" : L"roadconditions.json"), r.Body);
                Network::HttpResult e;
                e.Ok = ReadFileUtf8(dir + (l ? L"event_fr.json" : L"event.json"), e.Body) ||
                       ReadFileUtf8(dir + L"event.json", e.Body);
                if (!r.Ok || !Json::Parse(r.Body, rc[l], nullptr) || !rc[l].IsArray())
                    return false;
                if (e.Ok)
                    Json::Parse(e.Body, ev[l], nullptr);
                continue;
            }
            r = Network::HttpGet(base + L"roadconditions" + key + langs[l], {}, 60000);
            if (!r.Ok || !Json::Parse(r.Body, rc[l], nullptr) || !rc[l].IsArray())
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Data.Error = r.Ok ? L"bad road data" : (r.Status == 400 ? L"511 key not accepted" : r.Error);
                Log(L"roads: %s", m_Data.Error.c_str());
                return false;
            }
            Network::HttpResult e = Network::HttpGet(base + L"event" + key + langs[l], {}, 60000);
            if (e.Ok)
                Json::Parse(e.Body, ev[l], nullptr);
        }
        // French text for the same section: matched on the section's polyline.
        std::map<std::string, const Json::Value*> fr;
        for (const auto& r : rc[1].Arr)
            fr[r["EncodedPolyline"].Str()] = &r;
        std::map<long long, const Json::Value*> evFr;
        for (const auto& e : ev[1].Arr)
            evFr[(long long)e["ID"].Num()] = &e;

        std::vector<RoadStatus> out;
        std::vector<std::pair<long long, RoadAlert>> alerts;
        for (const auto& rt : s.RoadRoutes)
        {
            RoadStatus st;
            st.Name = rt.Name;
            for (size_t i = 0; i < rt.Highways.size(); ++i)
                st.Highways += (i ? L" · " : L"") + Widen(rt.Highways[i]);
            int worstSeen = -2;
            for (const auto& r : rc[0].Arr)
            {
                if (!OnRoute(rt, r["RoadwayName"].Str()))
                    continue;
                auto pts = DecodePolyline(r["EncodedPolyline"].Str());
                // A section counts only if a real share of it lies on the stretch: one that merely
                // touches the edge (Hwy 11 "Highway 655 to Moonbeam", heading away from Timmins) doesn't.
                double allKm = 0, boxKm = 0;
                for (size_t k = 1; k < pts.size(); ++k)
                {
                    double d = Geo::DistNm(pts[k - 1], pts[k]) * 1.852;
                    allKm += d;
                    if (InBox(rt, pts[k - 1].Lat, pts[k - 1].Lon) && InBox(rt, pts[k].Lat, pts[k].Lon))
                        boxKm += d;
                }
                if (boxKm < 2 || (boxKm < 0.3 * allKm && boxKm < 20))
                    continue;
                const Json::Value& conds = r["Condition"];
                RoadStatus::Section sec;
                double latSum = 0;
                // Some sections are drawn with both carriageways (and old alignments) in one line, so
                // their line is 2-3x the road. A road is rarely 1.2x longer than end-to-end, so cap there.
                double inKm = 0;
                const Geo::LL *inFirst = nullptr, *inLast = nullptr;
                for (size_t k = 0; k < pts.size(); ++k)
                {
                    latSum += pts[k].Lat;
                    bool in = InBox(rt, pts[k].Lat, pts[k].Lon);
                    if (in)
                    {
                        if (!inFirst)
                            inFirst = &pts[k];
                        inLast = &pts[k];
                    }
                    if (!k)
                        continue;
                    double d = Geo::DistNm(pts[k - 1], pts[k]) * 1.852;
                    sec.Km += d;
                    if (in && InBox(rt, pts[k - 1].Lat, pts[k - 1].Lon))
                        inKm += d;
                }
                if (pts.size() > 1)
                    sec.Km = std::min(sec.Km, 1.2 * Geo::DistNm(pts.front(), pts.back()) * 1.852 + 0.5);
                if (inFirst && inLast)
                    inKm = std::min(inKm, 1.2 * Geo::DistNm(*inFirst, *inLast) * 1.852 + 0.5);
                st.Km += inKm;
                sec.MidLat = pts.empty() ? 0 : latSum / pts.size();
                for (size_t i = 0; i < conds.Size(); ++i)
                    sec.Level = std::max(sec.Level, Severity(conds[i].Str()));
                sec.Where[0] = Widen(r["LocationDescription"].Str());
                {
                    auto itFr = fr.find(r["EncodedPolyline"].Str());
                    sec.Where[1] = itFr != fr.end() ? Widen((*itFr->second)["LocationDescription"].Str()) : sec.Where[0];
                }
                if (sec.Km > 0)
                    st.Sections.push_back(sec);
                for (size_t i = 0; i < conds.Size(); ++i)
                {
                    int sev = Severity(conds[i].Str());
                    if (sev <= worstSeen)
                        continue;
                    worstSeen = sev;
                    st.Cond[0] = Shorten(Widen(conds[i].Str()));
                    st.Where[0] = Widen(r["LocationDescription"].Str());
                    auto it = fr.find(r["EncodedPolyline"].Str());
                    const Json::Value* f = it == fr.end() ? nullptr : it->second;
                    st.Cond[1] = f && i < (*f)["Condition"].Size() ? Shorten(Widen((*f)["Condition"][i].Str())) : st.Cond[0];
                    st.Where[1] = f ? Widen((*f)["LocationDescription"].Str()) : st.Where[0];
                }
                std::string vis = ToUpperAscii(r["Visibility"].Str());
                if (vis == "POOR" || vis == "FAIR")
                    st.PoorVisibility = true;
                if (ToUpperAscii(r["Drifting"].Str()) == "YES")
                    st.Drifting = true;
            }
            st.Level = std::max(-1, worstSeen);
            // Every stretch is named north end first ("Cochrane – Timmins"), so north to south reads
            // left to right on the strip.
            std::sort(st.Sections.begin(), st.Sections.end(), [](const auto& a, const auto& b)
                      { return a.MidLat > b.MidLat; });
            // Closures and incidents happening right now (511 also lists planned ones days ahead).
            // Road data is live even in the demo replay, so this uses real time.
            double realNow = AppClock::RealNow();
            for (const auto& e : ev[0].Arr)
            {
                if (!OnRoute(rt, e["RoadwayName"].Str()) || !InBox(rt, e["Latitude"].Num(), e["Longitude"].Num()))
                    continue;
                double start = e["StartDate"].Num(0), end = e["PlannedEndDate"].Num(0);
                if (start > realNow + 60 || (end > 0 && realNow > end))
                    continue;
                std::string type = e["EventType"].Str(), desc = e["Description"].Str();
                bool closure = e["IsFullClosure"].Boolean() && desc.find("ramp") == std::string::npos;
                bool incident = type == "accidentsAndIncidents";
                if (!closure && !incident)
                    continue; // lane work and shoulder closures are noise here
                long long id = (long long)e["ID"].Num();
                if (std::any_of(alerts.begin(), alerts.end(), [&](const auto& a)
                                { return a.first == id; }))
                    continue;
                auto it = evFr.find(id);
                std::wstring text[2] = {ShortEvent(Widen(desc)),
                                        ShortEvent(it != evFr.end() ? Widen((*it->second)["Description"].Str()) : Widen(desc))};
                const wchar_t* dir[2] = {L"", L""};
                DirectionText(e["DirectionOfTravel"].Str(), dir);
                if (closure && st.Level < 4)
                {
                    // A full closure outranks any surface report.
                    st.Level = 4;
                    st.Cond[0] = std::wstring(L"Closed") + (*dir[0] ? L" " : L"") + dir[0];
                    st.Cond[1] = std::wstring(L"Fermée") + (*dir[1] ? L" " : L"") + dir[1];
                    st.Where[0] = text[0];
                    st.Where[1] = text[1];
                }
                if (incident && st.Incident[0].empty())
                {
                    st.Incident[0] = text[0];
                    st.Incident[1] = text[1];
                }
                RoadAlert a;
                a.Route = (int)(&rt - &s.RoadRoutes[0]);
                a.Closure = closure;
                for (int l = 0; l < 2; ++l)
                    a.Text[l] = (l ? L"Rte " : L"Hwy ") + st.Highways + L"  ·  " + rt.Name + L"  ·  " + text[l];
                alerts.push_back({id, a});
            }
            out.push_back(st);
        }
        std::stable_sort(alerts.begin(), alerts.end(), [](const auto& x, const auto& y)
                         { return x.second.Closure > y.second.Closure; });
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Data.Alerts.clear();
        for (auto& a : alerts)
            m_Data.Alerts.push_back(a.second);
        m_Data.Routes = std::move(out);
        m_Data.Updated = AppClock::Now();
        m_Data.Error.clear();
        return true;
    }

    bool RoadService::FetchCameraList(const Config::Settings& s)
    {
        std::wstring base = L"https://511on.ca/api/v2/get/cameras?format=json&key=" + Widen(s.RoadsKey);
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
        for (size_t ri = 0; ri < s.RoadRoutes.size(); ++ri)
        {
            const Config::RoadRoute& rt = s.RoadRoutes[ri];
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
        std::lock_guard<std::mutex> lock(m_Mutex);
        std::vector<RoadCamera> old = std::move(m_CamList);
        m_Slots = std::move(slots);
        m_SlotPos.assign(m_Slots.size(), 0);
        m_CamList.clear();
        m_BadCameras.clear(); // give every camera another chance twice a day
        for (const auto& opts : m_Slots)
            m_CamList.push_back(opts.front());
        // two slots never show the same view
        for (size_t i = 0; i < m_CamList.size(); ++i)
            for (size_t j = 0; j < i; ++j)
                if (m_CamList[j].ViewId == m_CamList[i].ViewId)
                    NextCamera(i);
        // keep pictures we already have
        for (auto& c : m_CamList)
            for (const auto& o : old)
                if (o.ViewId == c.ViewId)
                {
                    c.Jpeg = o.Jpeg;
                    c.Fetched = o.Fetched;
                    c.Hash = o.Hash;
                    c.Checked = o.Checked;
                    c.Polled = o.Polled;
                }
        m_CamListAt = AppClock::RealNow();
        PublishCameras();
        return !m_CamList.empty();
    }

    void RoadService::NextCamera(size_t slot)
    {
        if (slot >= m_Slots.size())
            return;
        const auto& opts = m_Slots[slot];
        for (size_t step = 1; step < opts.size(); ++step)
        {
            size_t p = (m_SlotPos[slot] + step) % opts.size();
            bool taken = m_BadCameras.count(opts[p].CameraId) > 0;
            for (size_t j = 0; j < m_CamList.size() && !taken; ++j)
                if (j != slot && m_CamList[j].ViewId == opts[p].ViewId)
                    taken = true;
            if (taken)
                continue;
            m_SlotPos[slot] = p;
            m_CamList[slot] = opts[p];
            Log(L"511 camera: now showing %s (%s)", m_CamList[slot].Location[0].c_str(), m_CamList[slot].Direction[0].c_str());
            return;
        }
        m_CamList[slot].Jpeg.reset(); // nothing else on this stretch works: no picture for it
    }

    void RoadService::PublishCameras()
    {
        double now = AppClock::RealNow();
        m_Data.Cameras.clear();
        for (const auto& c : m_CamList)
            if (c.Jpeg && now - c.Fetched < FrozenSec + 600)
                m_Data.Cameras.push_back(c);
    }

    // Refreshes the oldest images first (no key needed for the image URLs).
    void RoadService::FetchImages(size_t max)
    {
        auto url = [](int view)
        { return L"https://511on.ca/map/Cctv/" + std::to_wstring(view); };
        // Pass 0 refreshes the `max` oldest; later passes fetch the cameras switched in just now.
        for (int pass = 0; pass < 4; ++pass)
        {
            std::vector<int> order;
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                for (size_t i = 0; i < m_CamList.size(); ++i)
                    if (!m_BadCameras.count(m_CamList[i].CameraId) && (pass == 0 || m_CamList[i].Polled == 0))
                        order.push_back((int)i); // (a stretch with no working camera left is skipped)
                std::sort(order.begin(), order.end(), [&](int a, int b)
                          { return m_CamList[a].Polled < m_CamList[b].Polled; });
                if (order.size() > max)
                    order.resize(max);
            }
            if (order.empty())
                break;
            for (int i : order)
            {
                RoadCamera cam;
                {
                    std::lock_guard<std::mutex> lock(m_Mutex);
                    if (i >= (int)m_CamList.size())
                        break;
                    cam = m_CamList[i];
                }
                Network::HttpResult r = Network::HttpGet(url(cam.ViewId), {}, 30000);
                {
                    std::lock_guard<std::mutex> lock(m_Mutex);
                    if (i < (int)m_CamList.size() && m_CamList[i].ViewId == cam.ViewId)
                        m_CamList[i].Polled = AppClock::RealNow();
                }
                if (!IsJpeg(r))
                    continue; // network trouble: keep the picture we have
                uint64_t h = Fnv1a(r.Body);
                bool down;
                {
                    std::lock_guard<std::mutex> lock(m_Mutex);
                    down = h == MtoUnavailable || m_Placeholders.count(h) > 0;
                }
                // 511 can list a broken camera as "Enabled" and serve the same card for all its views.
                bool learnt = false;
                if (!down && !cam.Checked && cam.Sibling)
                {
                    Network::HttpResult r2 = Network::HttpGet(url(cam.Sibling), {}, 30000);
                    learnt = down = IsJpeg(r2) && Fnv1a(r2.Body) == h;
                }
                double now = AppClock::RealNow();
                std::lock_guard<std::mutex> lock(m_Mutex);
                if (i >= (int)m_CamList.size() || m_CamList[i].ViewId != cam.ViewId)
                    continue; // list replaced meanwhile
                RoadCamera& c = m_CamList[i];
                bool frozen = !down && h == c.Hash && c.Fetched > 0 && now - c.Fetched > FrozenSec;
                if (down || frozen)
                {
                    if (learnt)
                        m_Placeholders.insert(h);
                    Log(L"511 camera %s (%s) %s - switching", c.Location[0].c_str(), c.Direction[0].c_str(),
                        down ? L"is down" : L"hasn't updated in an hour");
                    m_BadCameras.insert(c.CameraId);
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
        std::lock_guard<std::mutex> lock(m_Mutex);
        PublishCameras();
    }

    void RoadService::Run()
    {
        double nextRoads = 0, nextImages = 0;
        for (;;)
        {
            double now = AppClock::RealNow();
            if (now >= nextRoads)
                nextRoads = now + (FetchRoads(m_Cfg) ? 600 : 120);
            if (m_Cfg.RoadCameras)
            {
                if (now - m_CamListAt > 12 * 3600)
                    FetchCameraList(m_Cfg);
                if (now >= nextImages)
                {
                    FetchImages(4); // a few at a time, so every image is a few minutes old at most
                    nextImages = now + 60;
                }
            }
            std::unique_lock<std::mutex> lock(m_Mutex);
            if (m_Cv.wait_for(lock, std::chrono::seconds(20), [this]
                              { return m_Stop; }))
                return;
        }
    }
}
