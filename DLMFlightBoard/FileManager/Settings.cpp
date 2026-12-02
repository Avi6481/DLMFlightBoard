#include "Common.hpp"
#include "Settings.h"

#include "Utils/Json.h"

namespace Config
{
    Settings g_Settings;

    const Airport* Settings::FindAirport(const std::string& code) const
    {
        std::string c = ToUpperAscii(code);
        for (const auto& a : Airports)
            if (a.Code == c)
                return &a;
        return nullptr;
    }

    void ApplyDefaultAirports(Settings& s)
    {
        auto add = [&](const char* code, const wchar_t* name, const wchar_t* city, double lat, double lon, double elev,
                       double rwy, bool route)
        {
            if (s.FindAirport(code))
                return;
            Airport a;
            a.Code = code;
            a.Name = name;
            a.City = city;
            a.Lat = lat;
            a.Lon = lon;
            a.ElevFt = elev;
            a.RunwayTrueDeg = rwy;
            a.Route = route;
            s.Airports.push_back(a);
        };
        add("CDT9", L"Detour Lake", L"DETOUR LAKE", 50.0439, -79.7462, 953, 91, true);
        add("CYTS", L"Timmins Victor M. Power", L"TIMMINS", 48.5697, -81.3767, 967, -1, true);
        add("CYYZ", L"Toronto Pearson", L"TORONTO", 43.6772, -79.6306, 569, -1, true);
        add("CYYB", L"North Bay Jack Garland", L"NORTH BAY", 46.3636, -79.4228, 1215, -1, true);
        add("CYSB", L"Sudbury", L"SUDBURY", 46.6250, -80.7989, 1141, -1, true);
        add("CYMO", L"Moosonee", L"MOOSONEE", 51.2920, -80.6085, 30, -1, false);
    }

    int ParseClock(const std::string& raw)
    {
        std::string t = Trim(raw);
        if (t.empty())
            return -1;
        int h = 0, m = 0, extraDays = 0;
        size_t plus = t.find('+');
        if (plus != std::string::npos)
        {
            extraDays = atoi(t.c_str() + plus + 1);
            t = Trim(t.substr(0, plus));
        }
        if (sscanf_s(t.c_str(), "%d:%d", &h, &m) != 2)
        {
            // Allow "0745"
            if (t.size() == 4 && isdigit((unsigned char)t[0]))
            {
                h = (t[0] - '0') * 10 + (t[1] - '0');
                m = (t[2] - '0') * 10 + (t[3] - '0');
            }
            else
            {
                return -1;
            }
        }
        if (h < 0 || h > 47 || m < 0 || m > 59)
            return -1;
        return extraDays * 1440 + h * 60 + m;
    }

    // "05:00-21:00" -> 300, 1260. Leaves both alone when the text isn't a valid range.
    static void ParseHours(const std::string& hours, int& startMin, int& endMin)
    {
        size_t dash = hours.find('-');
        if (dash == std::string::npos)
            return;
        int a = ParseClock(hours.substr(0, dash)), b = ParseClock(hours.substr(dash + 1));
        if (a >= 0 && b > a)
        {
            startMin = a;
            endMin = b;
        }
    }

    std::vector<std::string> StringList(const Json::Value& v)
    {
        std::vector<std::string> out;
        if (v.IsArray())
        {
            for (const auto& e : v.Arr)
                if (e.IsString())
                    out.push_back(e.S);
        }
        else if (v.IsString())
        {
            std::string cur;
            for (char c : v.S)
            {
                if (c == ',' || c == ' ')
                {
                    if (!cur.empty())
                        out.push_back(cur);
                    cur.clear();
                }
                else
                {
                    cur += c;
                }
            }
            if (!cur.empty())
                out.push_back(cur);
        }
        return out;
    }

    bool LoadSettings(const std::wstring& path, Settings& s, std::wstring& err)
    {
        std::string text;
        if (!ReadFileUtf8(path, text))
        {
            err = L"settings file not found: " + path;
            ApplyDefaultAirports(s);
            return false;
        }
        Json::Value root;
        std::string perr;
        if (!Json::Parse(text, root, &perr))
        {
            err = L"settings.json " + Widen(perr);
            ApplyDefaultAirports(s);
            return false;
        }

        if (root.Has("title"))
            s.Title = Widen(root["title"].Str());
        if (root.Has("subtitle"))
            s.Subtitle = Widen(root["subtitle"].Str());
        if (root.Has("subtitleFr"))
            s.SubtitleFr = Widen(root["subtitleFr"].Str());
        if (root.Has("home"))
            s.HomeCode = ToUpperAscii(root["home"].Str());

        for (const auto& a : root["airports"].Arr)
        {
            Airport ap;
            ap.Code = ToUpperAscii(a["code"].Str());
            if (ap.Code.empty())
                continue;
            ap.Name = Widen(a["name"].Str(ap.Code));
            ap.City = Widen(ToUpperAscii(a["city"].Str(Narrow(ap.Name))));
            ap.Lat = a["lat"].Num();
            ap.Lon = a["lon"].Num();
            ap.ElevFt = a["elevFt"].Num();
            ap.RunwayTrueDeg = a["runwayTrueDeg"].Num(-1);
            ap.ShowOnMap = a["showOnMap"].Boolean(true);
            ap.Route = a["route"].Boolean(true);
            s.Airports.push_back(ap);
        }
        ApplyDefaultAirports(s);

        for (const auto& f : root["feeds"].Arr)
        {
            if (f.Has("enabled") && !f["enabled"].Boolean(true))
                continue;
            FeedConfig fc;
            fc.Name = Widen(f["name"].Str("ADS-B"));
            fc.Url = Widen(f["url"].Str());
            fc.IntervalSec = std::max(1.0, f["intervalSec"].Num(10));
            for (const auto& h : f["headers"].Obj)
                fc.Headers.push_back({Widen(h.Key), Widen(h.Value.Str())});
            if (!fc.Url.empty())
                s.Feeds.push_back(fc);
        }

        const auto& mine = root["mineWeather"];
        if (mine.IsObject())
        {
            s.MineWeather.Enabled = mine["enabled"].Boolean(true);
            s.MineWeather.Station = Trim(mine["station"].Str(s.MineWeather.Station));
            s.MineWeather.Forecast = Trim(mine["forecast"].Str(s.MineWeather.Forecast));
            s.MineWeather.IntervalMin = std::clamp(mine["intervalMin"].Num(s.MineWeather.IntervalMin), 5.0, 120.0);
        }
        const auto& quiet = root["quiet"];
        if (quiet.IsObject())
            s.Quiet.Enabled = quiet["enabled"].Boolean(true);

        const auto& wx = root["weather"];
        if (wx.IsObject())
        {
            s.WeatherEnabled = wx["enabled"].Boolean(true);
            auto st = StringList(wx["stations"]);
            if (!st.empty())
            {
                s.WeatherStations.clear();
                for (auto& x : st)
                    s.WeatherStations.push_back(ToUpperAscii(x));
            }
            if (wx["cityPages"].IsArray())
            {
                s.WeatherCityPages.clear();
                for (const Json::Value& city : wx["cityPages"].Arr)
                    if (!city["city"].Str().empty() && !city["id"].Str().empty())
                        s.WeatherCityPages.push_back({Widen(ToUpperAscii(city["city"].Str())), city["id"].Str()});
            }
            s.WeatherIntervalMin = std::max(2.0, wx["intervalMin"].Num(10));
        }

        const auto& d = root["display"];
        if (d.IsObject())
        {
            s.Monitor = (int)d["monitor"].Num(s.Monitor);
            s.Fullscreen = d["fullscreen"].Boolean(s.Fullscreen);
            s.HideCursor = d["hideCursor"].Boolean(s.HideCursor);
            s.KeepAwake = d["keepAwake"].Boolean(s.KeepAwake);
            s.PixelShift = d["pixelShift"].Boolean(s.PixelShift);
            s.SyncInterval = std::clamp((int)d["syncInterval"].Num(s.SyncInterval), 1, 4);
            s.OtherTrafficNm = d["otherTrafficNm"].Num(s.OtherTrafficNm);
            s.ShowOtherTraffic = d["otherTraffic"].Boolean(s.ShowOtherTraffic);
            s.LandedHoldMin = d["landedHoldMin"].Num(s.LandedHoldMin);
            s.DepartedHoldMin = d["departedHoldMin"].Num(s.DepartedHoldMin);
            s.OnTimeToleranceMin = d["onTimeToleranceMin"].Num(s.OnTimeToleranceMin);
            if (d.Has("language"))
            {
                std::string l = ToLowerAscii(d["language"].Str());
                if (l == "en" || l == "fr" || l == "alternate")
                    s.Language = l;
            }
            s.LanguageSeconds = std::clamp(d["languageSeconds"].Num(s.LanguageSeconds), 5.0, 600.0);
            const auto& n = d["night"];
            if (n.IsObject())
            {
                s.NightEnabled = n["enabled"].Boolean(s.NightEnabled);
                s.NightWakeBeforeMin = std::max(15.0, n["wakeBeforeMin"].Num(s.NightWakeBeforeMin));
                s.NightAfterLastMin = std::max(0.0, n["afterLastFlightMin"].Num(s.NightAfterLastMin));
                int f = ParseClock(n["from"].Str()), t = ParseClock(n["to"].Str());
                if (f >= 0)
                    s.NightFromMin = f;
                if (t >= 0)
                    s.NightToMin = t;
            }
        }

        const auto& e = root["eta"];
        if (e.IsObject())
        {
            s.ApproachPadMin = e["approachPadMin"].Num(s.ApproachPadMin);
            s.DefaultCruiseKt = e["defaultCruiseKt"].Num(s.DefaultCruiseKt);
            s.TaxiOutMin = e["taxiOutMin"].Num(s.TaxiOutMin);
            s.TurnaroundMin = e["turnaroundMin"].Num(s.TurnaroundMin);
            s.DepartureGraceMin = e["departureGraceMin"].Num(s.DepartureGraceMin);
            s.LostSignalLandedNm = e["lostSignalLandedNm"].Num(s.LostSignalLandedNm);
        }

        const auto& ad = root["autoDetect"];
        if (ad.IsObject())
        {
            s.AutoDetect = ad["enabled"].Boolean(s.AutoDetect);
            s.AutoDetectNm = ad["radiusNm"].Num(s.AutoDetectNm);
            s.AutoDetectMaxAltFt = ad["maxAltFt"].Num(s.AutoDetectMaxAltFt);
            s.AutoMatch = ad["matchUnidentifiedFlights"].Boolean(s.AutoMatch);
            s.AutoMatchWithinNm = ad["matchWithinNm"].Num(s.AutoMatchWithinNm);
            if (ad.Has("callsignPrefixes"))
            {
                s.CallsignPrefixes.clear();
                for (auto& p : StringList(ad["callsignPrefixes"]))
                    s.CallsignPrefixes.push_back(ToUpperAscii(Trim(p)));
            }
        }

        const auto& ex = root["extras"];
        if (ex.IsObject())
        {
            s.WeatherAlerts = ex["weatherAlerts"].Boolean(s.WeatherAlerts);
            s.OverheadRoutes = ex["overheadRoutes"].Boolean(s.OverheadRoutes);
            s.OverheadNm = ex["overheadNm"].Num(s.OverheadNm);
            s.Aurora = ex["aurora"].Boolean(s.Aurora);
            s.AuroraMinKp = std::clamp(ex["auroraMinKp"].Num(s.AuroraMinKp), 1.0, 9.0);
        }

        const auto& tk = root["ticker"];
        if (tk.IsObject())
        {
            s.TickerEnabled = tk["enabled"].Boolean(s.TickerEnabled);
            s.TickerNews = tk["news"].Boolean(s.TickerNews);
            if (tk.Has("newsEn"))
                s.NewsUrl[0] = Widen(tk["newsEn"].Str());
            if (tk.Has("newsFr"))
                s.NewsUrl[1] = Widen(tk["newsFr"].Str());
            if (tk.Has("sourceEn"))
                s.NewsSource[0] = Widen(tk["sourceEn"].Str());
            if (tk.Has("sourceFr"))
                s.NewsSource[1] = Widen(tk["sourceFr"].Str());
            for (int language = 0; language < 2; ++language)
            {
                const Json::Value& feeds = tk[language == 0 ? "newsFeedsEn" : "newsFeedsFr"];
                if (!feeds.IsArray())
                    continue;

                auto& extra = s.ExtraNewsFeeds[language];
                extra.clear();
                for (const Json::Value& feed : feeds.Arr)
                {
                    const std::string source = Trim(feed["source"].Str());
                    const std::string url = Trim(feed["url"].Str());
                    if (!source.empty() && (url.starts_with("https://") || url.starts_with("http://")))
                        extra.push_back({Widen(source), Widen(url)});
                    if (extra.size() >= 8)
                        break;
                }
            }
        }

        const auto& rd = root["roads"];
        if (rd.IsObject())
        {
            s.RoadsEnabled = rd["enabled"].Boolean(s.RoadsEnabled);
            s.RoadsKey = Trim(rd["key"].Str());
            s.RoadCameras = rd["cameras"].Boolean(s.RoadCameras);
            if (rd["routes"].IsArray())
            {
                s.RoadRoutes.clear();
                for (const auto& r : rd["routes"].Arr)
                {
                    RoadRoute rt;
                    rt.Name = Widen(r["name"].Str());
                    for (auto& h : StringList(r["highways"]))
                        rt.Highways.push_back(ToUpperAscii(Trim(h)));
                    const auto& b = r["box"];
                    if (rt.Name.empty() || rt.Highways.empty() || b.Size() != 4)
                        continue;
                    for (int i = 0; i < 4; ++i)
                        rt.Box[i] = b[(size_t)i].Num();
                    s.RoadRoutes.push_back(rt);
                }
            }
        }
        if (s.RoadRoutes.empty())
        {
            // The drives home from the airports the mine flies to.
            s.RoadRoutes = {
                {L"Cochrane – Timmins", {"11", "655"}, {48.45, -81.45, 49.13, -80.95}},
                {L"Timmins – Sudbury", {"144"}, {46.40, -81.90, 48.50, -81.15}},
                {L"Sudbury – Barrie", {"69", "400"}, {44.39, -81.00, 46.45, -79.60}},
                {L"Cochrane – North Bay", {"11"}, {46.33, -81.10, 49.13, -79.40}},
                {L"North Bay – Barrie", {"11"}, {44.39, -79.70, 46.30, -79.15}},
            };
        }

        const auto& fa = root["aeroapi"];
        if (fa.IsObject())
        {
            s.Aeroapi.Enabled = fa["enabled"].Boolean(false);
            s.Aeroapi.ApiKey = Widen(Trim(fa["apiKey"].Str()));
            s.Aeroapi.MaxCallsPerDay = std::clamp((int)fa["maxCallsPerDay"].Num(s.Aeroapi.MaxCallsPerDay), 1, 2000);
            ParseHours(fa["activeHours"].Str(), s.Aeroapi.ActiveStartMin, s.Aeroapi.ActiveEndMin);
            if (s.Aeroapi.ApiKey.empty() || s.Aeroapi.ApiKey == L"YOUR-KEY")
                s.Aeroapi.Enabled = false;
        }

        const auto& web = root["flightaware"];
        if (web.IsObject())
        {
            s.FlightawareWeb.Enabled = web["enabled"].Boolean(true);
            s.FlightawareWeb.IntervalMin = std::clamp(web["intervalMin"].Num(s.FlightawareWeb.IntervalMin), 5.0, 120.0);
            s.FlightawareWeb.CloseIntervalMin = std::clamp(web["closeIntervalMin"].Num(s.FlightawareWeb.CloseIntervalMin), 1.0, 10.0);
            s.FlightawareWeb.Trace = web["trace"].Boolean(false);
            s.FlightawareWeb.AdsbFastSec = std::clamp(web["adsbFastSec"].Num(s.FlightawareWeb.AdsbFastSec), 5.0, 300.0);
            s.FlightawareWeb.AdsbCruiseMin = std::clamp(web["adsbCruiseMin"].Num(s.FlightawareWeb.AdsbCruiseMin), 1.0, 30.0);
            s.FlightawareWeb.AdsbTakeoffMin = std::clamp(web["adsbTakeoffMin"].Num(s.FlightawareWeb.AdsbTakeoffMin), 0.0, 60.0);
            s.FlightawareWeb.AdsbLandingMin = std::clamp(web["adsbLandingMin"].Num(s.FlightawareWeb.AdsbLandingMin), 0.0, 60.0);
            s.FlightawareWeb.CloseBeforeMin = std::clamp(web["closeBeforeMin"].Num(s.FlightawareWeb.CloseBeforeMin), 0.0, 120.0);
            s.FlightawareWeb.AdsbIdleSec = web["adsbIdleSec"].Num(s.FlightawareWeb.AdsbIdleSec);
            if (s.FlightawareWeb.AdsbIdleSec > 0) // 0 = off while quiet
                s.FlightawareWeb.AdsbIdleSec = std::clamp(s.FlightawareWeb.AdsbIdleSec, 10.0, 600.0);
            else
                s.FlightawareWeb.AdsbIdleSec = 0;
            ParseHours(web["activeHours"].Str(), s.FlightawareWeb.ActiveStartMin, s.FlightawareWeb.ActiveEndMin);
        }

        const auto& m = root["map"];
        if (m.IsObject())
        {
            s.MapMinLat = m["minLat"].Num(s.MapMinLat);
            s.MapMaxLat = m["maxLat"].Num(s.MapMaxLat);
            s.MapMinLon = m["minLon"].Num(s.MapMinLon);
            s.MapMaxLon = m["maxLon"].Num(s.MapMaxLon);
            if (m["places"].IsArray())
            {
                s.MapPlaces.clear();
                for (auto& p : StringList(m["places"]))
                    s.MapPlaces.push_back(Widen(p));
            }
            const auto& rr = m["rangeRingsNm"];
            if (rr.IsArray())
            {
                for (int i = 0; i < 3; ++i)
                    s.MapRangeRingsNm[i] = rr[(size_t)i].Num(0);
            }
        }

        // API keys live in secrets.json next to settings.json, so settings.json can go in git.
        // A key written straight into settings.json still works.
        size_t slash = path.find_last_of(L"\\/");
        std::wstring secretsPath = (slash == std::wstring::npos ? L"" : path.substr(0, slash + 1)) + L"secrets.json";
        std::string secretsText;
        Json::Value sec;
        if (ReadFileUtf8(secretsPath, secretsText) && Json::Parse(secretsText, sec, nullptr) && sec.IsObject())
        {
            std::string k = Trim(sec["roadsKey"].Str());
            if (!k.empty() && s.RoadsKey.empty())
                s.RoadsKey = k;
            std::string a = Trim(sec["aeroapiKey"].Str());
            if (!a.empty() && s.Aeroapi.ApiKey.empty())
                s.Aeroapi.ApiKey = Widen(a);
        }
        return true;
    }
}
