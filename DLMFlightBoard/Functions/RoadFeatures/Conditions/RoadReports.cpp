#include "Common.hpp"
#include "Conditions.h"
#include "ConditionsInternal.h"

#include "Network/Http.h"
#include "Utils/Json.h"

namespace Features::Roads::Conditions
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

    bool InBox(const Config::RoadRoute& rt, double lat, double lon)
    {
        return lat >= rt.Box[0] && lat <= rt.Box[2] && lon >= rt.Box[1] && lon <= rt.Box[3];
    }

    bool OnRoute(const Config::RoadRoute& rt, const std::string& roadway)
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

    bool FetchRoads()
    {
        std::wstring base = L"https://511on.ca/api/v2/get/";
        std::wstring key = L"?format=json&key=" + Widen(Config::g_Settings.RoadsKey);
        Json::Value rc[2], ev[2];
        const wchar_t* langs[2] = {L"&lang=en", L"&lang=fr"};
        for (int l = 0; l < 2; ++l)
        {
            Network::HttpResult r;
            if (!Config::g_Settings.RoadsTestDir.empty())
            { // saved responses: roadconditions[_fr].json, event[_fr].json
                std::wstring dir = Config::g_Settings.RoadsTestDir + L"\\";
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
                std::lock_guard<std::mutex> lock(g_Mutex);
                g_Data.Error = r.Ok ? L"bad road data" : (r.Status == 400 ? L"511 key not accepted" : r.Error);
                Log(L"roads: %s", g_Data.Error.c_str());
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
        for (const auto& rt : Config::g_Settings.RoadRoutes)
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
                std::wstring description[2] = {Widen(desc), it != evFr.end() ? Widen((*it->second)["Description"].Str()) : Widen(desc)};
                std::wstring text[2];
                for (int language = 0; language < 2; ++language)
                {
                    auto& line = description[language];
                    std::replace_if(line.begin(), line.end(), [](wchar_t ch)
                                    { return ch == L'\r' || ch == L'\n' || ch == L'\t'; }, L' ');
                    text[language] = ShortEvent(line);
                }
                const wchar_t* dir[2] = {L"", L""};
                DirectionText(e["DirectionOfTravel"].Str(), dir);
                const bool showClosure = closure && st.Level < 4;
                const bool showIncident = incident && st.Incident[0].empty();
                if (showClosure)
                {
                    // A full closure outranks any surface report.
                    st.Level = 4;
                    st.Cond[0] = std::wstring(L"Closed") + (*dir[0] ? L" " : L"") + dir[0];
                    st.Cond[1] = std::wstring(L"Fermée") + (*dir[1] ? L" " : L"") + dir[1];
                    st.Where[0] = text[0];
                    st.Where[1] = text[1];
                }
                if (showIncident)
                {
                    st.Incident[0] = text[0];
                    st.Incident[1] = text[1];
                }
                if (showClosure || (showIncident && st.Level < 4))
                {
                    st.EventDescription[0] = std::move(description[0]);
                    st.EventDescription[1] = std::move(description[1]);
                }
                RoadAlert a;
                a.Route = (int)(&rt - &Config::g_Settings.RoadRoutes[0]);
                a.Closure = closure;
                for (int l = 0; l < 2; ++l)
                    a.Text[l] = (l ? L"Rte " : L"Hwy ") + st.Highways + L"  ·  " + rt.Name + L"  ·  " + text[l];
                alerts.push_back({id, a});
            }
            out.push_back(st);
        }
        std::stable_sort(alerts.begin(), alerts.end(), [](const auto& x, const auto& y)
                         { return x.second.Closure > y.second.Closure; });
        std::lock_guard<std::mutex> lock(g_Mutex);
        g_Data.Alerts.clear();
        for (auto& a : alerts)
            g_Data.Alerts.push_back(a.second);
        g_Data.Routes = std::move(out);
        g_Data.Updated = AppClock::Now();
        g_Data.Error.clear();
        return true;
    }
}
