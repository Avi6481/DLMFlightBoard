#include "Core/Config/Config.h"

#include "Core/Common/Common.h"
#include "Core/Common/Json.h"

const Airport* Settings::FindAirport(const std::string& code) const {
    std::string c = ToUpperAscii(code);
    for (const auto& a : airports)
        if (a.code == c) return &a;
    return nullptr;
}

void ApplyDefaultAirports(Settings& s) {
    auto add = [&](const char* code, const wchar_t* name, const wchar_t* city, double lat, double lon, double elev,
                   double rwy) {
        if (s.FindAirport(code)) return;
        Airport a;
        a.code = code;
        a.name = name;
        a.city = city;
        a.lat = lat;
        a.lon = lon;
        a.elevFt = elev;
        a.runwayTrueDeg = rwy;
        s.airports.push_back(a);
    };
    add("CDT9", L"Detour Lake", L"DETOUR LAKE", 50.0439, -79.7462, 953, 91);
    add("CYTS", L"Timmins Victor M. Power", L"TIMMINS", 48.5697, -81.3767, 967, -1);
    add("CYYZ", L"Toronto Pearson", L"TORONTO", 43.6772, -79.6306, 569, -1);
    add("CYYB", L"North Bay Jack Garland", L"NORTH BAY", 46.3636, -79.4228, 1215, -1);
    add("CYSB", L"Sudbury", L"SUDBURY", 46.6250, -80.7989, 1141, -1);
}

bool ReadFileUtf8(const std::wstring& path, std::string& out) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    GetFileSizeEx(h, &size);
    out.resize((size_t)size.QuadPart);
    DWORD read = 0;
    BOOL ok = out.empty() ? TRUE : ReadFile(h, out.data(), (DWORD)out.size(), &read, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    out.resize(read);
    return true;
}

int ParseClock(const std::string& raw) {
    std::string t = Trim(raw);
    if (t.empty()) return -1;
    int h = 0, m = 0, extraDays = 0;
    size_t plus = t.find('+');
    if (plus != std::string::npos) {
        extraDays = atoi(t.c_str() + plus + 1);
        t = Trim(t.substr(0, plus));
    }
    if (sscanf_s(t.c_str(), "%d:%d", &h, &m) != 2) {
        // Allow "0745"
        if (t.size() == 4 && isdigit((unsigned char)t[0])) {
            h = (t[0] - '0') * 10 + (t[1] - '0');
            m = (t[2] - '0') * 10 + (t[3] - '0');
        } else {
            return -1;
        }
    }
    if (h < 0 || h > 47 || m < 0 || m > 59) return -1;
    return extraDays * 1440 + h * 60 + m;
}

static std::vector<std::string> StringList(const json::Value& v) {
    std::vector<std::string> out;
    if (v.isArray()) {
        for (const auto& e : v.arr)
            if (e.isString()) out.push_back(e.s);
    } else if (v.isString()) {
        std::string cur;
        for (char c : v.s) {
            if (c == ',' || c == ' ') {
                if (!cur.empty()) out.push_back(cur);
                cur.clear();
            } else {
                cur += c;
            }
        }
        if (!cur.empty()) out.push_back(cur);
    }
    return out;
}

bool LoadSettings(const std::wstring& path, Settings& s, std::wstring& err) {
    std::string text;
    if (!ReadFileUtf8(path, text)) {
        err = L"settings file not found: " + path;
        ApplyDefaultAirports(s);
        return false;
    }
    json::Value root;
    std::string perr;
    if (!json::Parse(text, root, &perr)) {
        err = L"settings.json " + Widen(perr);
        ApplyDefaultAirports(s);
        return false;
    }

    if (root.has("title")) s.title = Widen(root["title"].str());
    if (root.has("subtitle")) s.subtitle = Widen(root["subtitle"].str());
    if (root.has("subtitleFr")) s.subtitleFr = Widen(root["subtitleFr"].str());
    if (root.has("home")) s.home = ToUpperAscii(root["home"].str());

    for (const auto& a : root["airports"].arr) {
        Airport ap;
        ap.code = ToUpperAscii(a["code"].str());
        if (ap.code.empty()) continue;
        ap.name = Widen(a["name"].str(ap.code));
        ap.city = Widen(ToUpperAscii(a["city"].str(Narrow(ap.name))));
        ap.lat = a["lat"].num();
        ap.lon = a["lon"].num();
        ap.elevFt = a["elevFt"].num();
        ap.runwayTrueDeg = a["runwayTrueDeg"].num(-1);
        ap.showOnMap = a["showOnMap"].boolean(true);
        ap.route = a["route"].boolean(true);
        s.airports.push_back(ap);
    }
    ApplyDefaultAirports(s);

    for (const auto& f : root["feeds"].arr) {
        if (f.has("enabled") && !f["enabled"].boolean(true)) continue;
        FeedConfig fc;
        fc.name = Widen(f["name"].str("ADS-B"));
        fc.url = Widen(f["url"].str());
        fc.intervalSec = std::max(1.0, f["intervalSec"].num(10));
        for (const auto& h : f["headers"].obj) fc.headers.push_back({Widen(h.key), Widen(h.value.str())});
        if (!fc.url.empty()) s.feeds.push_back(fc);
    }

    const auto& wx = root["weather"];
    if (wx.isObject()) {
        s.weatherEnabled = wx["enabled"].boolean(true);
        auto st = StringList(wx["stations"]);
        if (!st.empty()) {
            s.weatherStations.clear();
            for (auto& x : st) s.weatherStations.push_back(ToUpperAscii(x));
        }
        s.weatherIntervalMin = std::max(2.0, wx["intervalMin"].num(10));
    }

    const auto& d = root["display"];
    if (d.isObject()) {
        s.monitor = (int)d["monitor"].num(s.monitor);
        s.fullscreen = d["fullscreen"].boolean(s.fullscreen);
        s.hideCursor = d["hideCursor"].boolean(s.hideCursor);
        s.keepAwake = d["keepAwake"].boolean(s.keepAwake);
        s.pixelShift = d["pixelShift"].boolean(s.pixelShift);
        s.syncInterval = std::clamp((int)d["syncInterval"].num(s.syncInterval), 1, 4);
        s.otherTrafficNm = d["otherTrafficNm"].num(s.otherTrafficNm);
        s.showOtherTraffic = d["otherTraffic"].boolean(s.showOtherTraffic);
        s.landedHoldMin = d["landedHoldMin"].num(s.landedHoldMin);
        s.departedHoldMin = d["departedHoldMin"].num(s.departedHoldMin);
        s.onTimeToleranceMin = d["onTimeToleranceMin"].num(s.onTimeToleranceMin);
        if (d.has("language")) {
            std::string l = ToLowerAscii(d["language"].str());
            if (l == "en" || l == "fr" || l == "alternate") s.language = l;
        }
        s.languageSeconds = std::clamp(d["languageSeconds"].num(s.languageSeconds), 5.0, 600.0);
        const auto& n = d["night"];
        if (n.isObject()) {
            s.nightEnabled = n["enabled"].boolean(s.nightEnabled);
            s.nightWakeBeforeMin = std::max(15.0, n["wakeBeforeMin"].num(s.nightWakeBeforeMin));
            s.nightAfterLastMin = std::max(0.0, n["afterLastFlightMin"].num(s.nightAfterLastMin));
            int f = ParseClock(n["from"].str()), t = ParseClock(n["to"].str());
            if (f >= 0) s.nightFromMin = f;
            if (t >= 0) s.nightToMin = t;
        }
    }

    const auto& e = root["eta"];
    if (e.isObject()) {
        s.approachPadMin = e["approachPadMin"].num(s.approachPadMin);
        s.defaultCruiseKt = e["defaultCruiseKt"].num(s.defaultCruiseKt);
        s.taxiOutMin = e["taxiOutMin"].num(s.taxiOutMin);
        s.turnaroundMin = e["turnaroundMin"].num(s.turnaroundMin);
        s.departureGraceMin = e["departureGraceMin"].num(s.departureGraceMin);
        s.lostSignalLandedNm = e["lostSignalLandedNm"].num(s.lostSignalLandedNm);
    }

    const auto& ad = root["autoDetect"];
    if (ad.isObject()) {
        s.autoDetect = ad["enabled"].boolean(s.autoDetect);
        s.autoDetectNm = ad["radiusNm"].num(s.autoDetectNm);
        s.autoDetectMaxAltFt = ad["maxAltFt"].num(s.autoDetectMaxAltFt);
        s.autoMatch = ad["matchUnidentifiedFlights"].boolean(s.autoMatch);
        s.autoMatchWithinNm = ad["matchWithinNm"].num(s.autoMatchWithinNm);
        if (ad.has("callsignPrefixes")) {
            s.callsignPrefixes.clear();
            for (auto& p : StringList(ad["callsignPrefixes"])) s.callsignPrefixes.push_back(ToUpperAscii(Trim(p)));
        }
    }

    const auto& ex = root["extras"];
    if (ex.isObject()) {
        s.weatherAlerts = ex["weatherAlerts"].boolean(s.weatherAlerts);
        s.overheadRoutes = ex["overheadRoutes"].boolean(s.overheadRoutes);
        s.overheadNm = ex["overheadNm"].num(s.overheadNm);
        s.aurora = ex["aurora"].boolean(s.aurora);
        s.auroraMinKp = std::clamp(ex["auroraMinKp"].num(s.auroraMinKp), 1.0, 9.0);
    }

    const auto& tk = root["ticker"];
    if (tk.isObject()) {
        s.tickerEnabled = tk["enabled"].boolean(s.tickerEnabled);
        s.tickerNews = tk["news"].boolean(s.tickerNews);
        if (tk.has("newsEn")) s.newsUrl[0] = Widen(tk["newsEn"].str());
        if (tk.has("newsFr")) s.newsUrl[1] = Widen(tk["newsFr"].str());
        if (tk.has("sourceEn")) s.newsSource[0] = Widen(tk["sourceEn"].str());
        if (tk.has("sourceFr")) s.newsSource[1] = Widen(tk["sourceFr"].str());
    }

    const auto& rd = root["roads"];
    if (rd.isObject()) {
        s.roadsEnabled = rd["enabled"].boolean(s.roadsEnabled);
        s.roadsKey = Trim(rd["key"].str());
        s.roadCameras = rd["cameras"].boolean(s.roadCameras);
        if (rd["routes"].isArray()) {
            s.roadRoutes.clear();
            for (const auto& r : rd["routes"].arr) {
                RoadRoute rt;
                rt.name = Widen(r["name"].str());
                for (auto& h : StringList(r["highways"])) rt.highways.push_back(ToUpperAscii(Trim(h)));
                const auto& b = r["box"];
                if (rt.name.empty() || rt.highways.empty() || b.size() != 4) continue;
                for (int i = 0; i < 4; ++i) rt.box[i] = b[(size_t)i].num();
                s.roadRoutes.push_back(rt);
            }
        }
    }
    if (s.roadRoutes.empty()) {
        // The drives home from the airports the mine flies to.
        s.roadRoutes = {
            {L"Cochrane – Timmins", {"11", "655"}, {48.45, -81.45, 49.13, -80.95}},
            {L"Timmins – Sudbury", {"144"}, {46.40, -81.90, 48.50, -81.15}},
            {L"Sudbury – Barrie", {"69", "400"}, {44.39, -81.00, 46.45, -79.60}},
            {L"Cochrane – North Bay", {"11"}, {46.33, -81.10, 49.13, -79.40}},
            {L"North Bay – Barrie", {"11"}, {44.39, -79.70, 46.30, -79.15}},
        };
    }

    const auto& fa = root["aeroapi"];
    if (fa.isObject()) {
        s.aeroapi.enabled = fa["enabled"].boolean(false);
        s.aeroapi.apiKey = Widen(Trim(fa["apiKey"].str()));
        s.aeroapi.maxCallsPerDay = std::clamp((int)fa["maxCallsPerDay"].num(s.aeroapi.maxCallsPerDay), 1, 2000);
        std::string hours = fa["activeHours"].str();
        size_t dash = hours.find('-');
        if (dash != std::string::npos) {
            int a = ParseClock(hours.substr(0, dash)), b = ParseClock(hours.substr(dash + 1));
            if (a >= 0 && b > a) {
                s.aeroapi.activeStartMin = a;
                s.aeroapi.activeEndMin = b;
            }
        }
        if (s.aeroapi.apiKey.empty() || s.aeroapi.apiKey == L"YOUR-KEY") s.aeroapi.enabled = false;
    }

    const auto& m = root["map"];
    if (m.isObject()) {
        s.mapMinLat = m["minLat"].num(s.mapMinLat);
        s.mapMaxLat = m["maxLat"].num(s.mapMaxLat);
        s.mapMinLon = m["minLon"].num(s.mapMinLon);
        s.mapMaxLon = m["maxLon"].num(s.mapMaxLon);
        if (m["places"].isArray()) {
            s.mapPlaces.clear();
            for (auto& p : StringList(m["places"])) s.mapPlaces.push_back(Widen(p));
        }
        const auto& rr = m["rangeRingsNm"];
        if (rr.isArray()) {
            for (int i = 0; i < 3; ++i) s.mapRangeRingsNm[i] = rr[(size_t)i].num(0);
        }
    }

    // API keys live in secrets.json next to settings.json, so settings.json can go in git.
    // A key written straight into settings.json still works.
    size_t slash = path.find_last_of(L"\\/");
    std::wstring secretsPath = (slash == std::wstring::npos ? L"" : path.substr(0, slash + 1)) + L"secrets.json";
    std::string secretsText;
    json::Value sec;
    if (ReadFileUtf8(secretsPath, secretsText) && json::Parse(secretsText, sec, nullptr) && sec.isObject()) {
        std::string k = Trim(sec["roadsKey"].str());
        if (!k.empty() && s.roadsKey.empty()) s.roadsKey = k;
        std::string a = Trim(sec["aeroapiKey"].str());
        if (!a.empty() && s.aeroapi.apiKey.empty()) s.aeroapi.apiKey = Widen(a);
    }
    return true;
}

bool ParseSchedule(const std::string& text, Schedule& s, std::wstring& err) {
    json::Value root;
    std::string perr;
    if (!json::Parse(text, root, &perr)) {
        err = L"schedule.json " + Widen(perr);
        return false;
    }
    Schedule out;
    out.notice = Widen(root["notice"].str());
    static const char* dayNames[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
    int index = 0;
    for (const auto& f : root["flights"].arr) {
        ++index;
        ScheduledFlight sf;
        sf.flight = Trim(f["flight"].str());
        sf.from = ToUpperAscii(Trim(f["from"].str()));
        sf.to = ToUpperAscii(Trim(f["to"].str()));
        sf.depMin = ParseClock(f["dep"].str());
        sf.arrMin = ParseClock(f["arr"].str());
        if (sf.flight.empty() || sf.from.empty() || sf.to.empty() || sf.depMin < 0 || sf.arrMin < 0) {
            err = L"schedule.json: flight #" + std::to_wstring(index) +
                  L" needs \"flight\", \"from\", \"to\", \"dep\" and \"arr\" (HH:MM)";
            return false;
        }
        if (sf.arrMin < sf.depMin) sf.arrMin += 1440;
        for (auto& d : StringList(f["days"])) {
            std::string u = ToUpperAscii(d).substr(0, 3);
            for (int i = 0; i < 7; ++i)
                if (u == dayNames[i]) sf.days.push_back(i);
        }
        sf.date = Trim(f["date"].str());
        sf.callsign = ToUpperAscii(Trim(f["callsign"].str()));
        sf.registration = ToUpperAscii(Trim(f["registration"].str()));
        sf.hex = Trim(f["hex"].str());
        for (auto& c : sf.hex) c = (char)tolower((unsigned char)c);
        sf.aircraft = Widen(f["aircraft"].str());
        sf.op = Widen(f["operator"].str());
        sf.remark = Widen(f["remark"].str());
        sf.route = Widen(f["route"].str());
        sf.status = ToUpperAscii(Trim(f["status"].str()));
        sf.estDepMin = ParseClock(f["estDep"].str());
        sf.estArrMin = ParseClock(f["estArr"].str());
        if (sf.estDepMin >= 0 && sf.estDepMin < sf.depMin - 720) sf.estDepMin += 1440;
        if (sf.estArrMin >= 0 && sf.estArrMin < sf.depMin) sf.estArrMin += 1440;
        sf.inbound = Trim(f["inbound"].str());
        out.flights.push_back(std::move(sf));
    }
    s = std::move(out);
    return true;
}

bool LoadSchedule(const std::wstring& path, Schedule& s, std::wstring& err) {
    std::string text;
    if (!ReadFileUtf8(path, text)) {
        err = L"schedule file not found: " + path;
        return false;
    }
    return ParseSchedule(text, s, err);
}
