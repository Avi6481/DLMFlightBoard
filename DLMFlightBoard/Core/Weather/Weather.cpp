#include "Core/Weather/Weather.h"

#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Weather
{
    std::wstring DescribeWeather(const std::string& wx, const std::string& cover, bool fr)
    {
        // Use the first (most significant) group of the METAR weather string.
        std::string g = wx.substr(0, wx.find(' '));
        if (!g.empty())
        {
            int intensity = 0; // -1 light, +1 heavy
            if (g[0] == '-')
            {
                intensity = -1;
                g = g.substr(1);
            }
            else if (g[0] == '+')
            {
                intensity = 1;
                g = g.substr(1);
            }
            if (g.rfind("VC", 0) == 0)
                g = g.substr(2);
            // French adjectives follow the noun and agree with it: f = feminine, p = plural.
            struct
            {
                const char* Code;
                const wchar_t* En;
                const wchar_t* Fr;
                const char* Agree;
            } table[] = {
                {"TSRA", L"THUNDERSTORM", L"ORAGE", "m"},
                {"TS", L"THUNDERSTORM", L"ORAGE", "m"},
                {"FZRA", L"FREEZING RAIN", L"PLUIE VERGLAÇANTE", "f"},
                {"FZDZ", L"FREEZING DRIZZLE", L"BRUINE VERGLAÇANTE", "f"},
                {"FZFG", L"FREEZING FOG", L"BROUILLARD GIVRANT", "m"},
                {"BLSN", L"BLOWING SNOW", L"POUDRERIE", "f"},
                {"DRSN", L"DRIFTING SNOW", L"POUDRERIE BASSE", "f"},
                {"SHSN", L"SNOW SHOWERS", L"AVERSES DE NEIGE", "fp"},
                {"SHRA", L"SHOWERS", L"AVERSES", "fp"},
                {"RASN", L"RAIN AND SNOW", L"PLUIE ET NEIGE", "f"},
                {"SNRA", L"SNOW AND RAIN", L"NEIGE ET PLUIE", "f"},
                {"SN", L"SNOW", L"NEIGE", "f"},
                {"RA", L"RAIN", L"PLUIE", "f"},
                {"DZ", L"DRIZZLE", L"BRUINE", "f"},
                {"PL", L"ICE PELLETS", L"GRÉSIL", "m"},
                {"GR", L"HAIL", L"GRÊLE", "f"},
                {"GS", L"SMALL HAIL", L"PETITE GRÊLE", "f"},
                {"SG", L"SNOW GRAINS", L"NEIGE EN GRAINS", "f"},
                {"IC", L"ICE CRYSTALS", L"CRISTAUX DE GLACE", "mp"},
                {"UP", L"PRECIPITATION", L"PRÉCIPITATIONS", "fp"},
                {"FG", L"FOG", L"BROUILLARD", "m"},
                {"BR", L"MIST", L"BRUME", "f"},
                {"HZ", L"HAZE", L"BRUME SÈCHE", "f"},
                {"FU", L"SMOKE", L"FUMÉE", "f"},
                {"SH", L"SHOWERS", L"AVERSES", "fp"},
            };
            for (const auto& t : table)
                if (g.rfind(t.Code, 0) == 0)
                {
                    // "LIGHT MIST" reads oddly; intensity only applies to precipitation.
                    bool precip = g != "BR" && g != "FG" && g != "HZ" && g != "FU" && g.rfind("FZFG", 0) != 0;
                    if (!precip)
                        intensity = 0;
                    if (!fr)
                        return std::wstring(intensity < 0 ? L"LIGHT " : intensity > 0 ? L"HEAVY "
                                                                                      : L"") +
                               t.En;
                    std::string a = t.Agree;
                    bool f = a[0] == 'f', p = a.size() > 1;
                    std::wstring adj = intensity < 0   ? (p ? L" FAIBLES" : L" FAIBLE")
                                       : intensity > 0 ? (f ? (p ? L" FORTES" : L" FORTE") : (p ? L" FORTS" : L" FORT"))
                                                       : L"";
                    return t.Fr + adj;
                }
        }
        if (cover == "CLR" || cover == "SKC" || cover == "CAVOK" || cover == "NSC")
            return fr ? L"DÉGAGÉ" : L"CLEAR";
        if (cover == "FEW")
            return fr ? L"PEU NUAGEUX" : L"MOSTLY CLEAR";
        if (cover == "SCT")
            return fr ? L"PARTIELLEMENT NUAGEUX" : L"PARTLY CLOUDY";
        if (cover == "BKN")
            return fr ? L"GÉNÉRALEMENT NUAGEUX" : L"MOSTLY CLOUDY";
        if (cover == "OVC")
            return fr ? L"COUVERT" : L"OVERCAST";
        if (cover == "OVX")
            return fr ? L"CIEL OBSCURCI" : L"OBSCURED";
        return L"";
    }

    static std::wstring PlaceFromName(const std::string& name)
    {
        std::string out;
        for (char c : name)
        {
            if (c == '/' || c == ',' || c == '(')
                break;
            out += c;
        }
        out = Trim(out);
        // Drop trailing words like "Arpt" / "Intl" / "Airport".
        for (const char* tail : {" Arpt", " Airport", " Intl", " Rgnl", " Muni"})
        {
            size_t p = out.find(tail);
            if (p != std::string::npos)
                out = out.substr(0, p);
        }
        return Widen(ToUpperAscii(Trim(out)));
    }

    void WeatherService::Start(const Config::Settings& s)
    {
        Stop();
        m_Stations = s.WeatherStations;
        m_Airports = s.Airports;
        m_IntervalSec = s.WeatherIntervalMin * 60;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
        }
        if (!s.WeatherEnabled || m_Stations.empty())
            return;
        m_Thread = std::thread(&WeatherService::Run, this);
    }

    void WeatherService::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if (m_Thread.joinable())
            m_Thread.join();
    }

    void WeatherService::SetStatic(const std::vector<Metar>& m)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Data = m;
    }

    std::vector<Metar> WeatherService::Snapshot() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Data;
    }

    bool WeatherService::FetchOnce(const Config::Settings& s)
    {
        if (m_Stations.empty())
        {
            m_Stations = s.WeatherStations;
            m_Airports = s.Airports;
        }
        std::wstring ids;
        for (const auto& st : m_Stations)
            ids += (ids.empty() ? L"" : L",") + Widen(st);
        std::wstring url = L"https://aviationweather.gov/api/data/metar?format=json&ids=" + ids;
        Network::HttpResult r = Network::HttpGet(url, {}, 20000);
        if (r.Ok)
        {
            Json::Value root;
            std::string err;
            if (Json::Parse(r.Body, root, &err) && root.IsArray())
            {
                std::vector<Metar> list;
                for (const auto& st : m_Stations)
                {
                    for (const auto& v : root.Arr)
                    {
                        if (ToUpperAscii(v["icaoId"].Str()) != st)
                            continue;
                        Metar m;
                        m.Station = st;
                        m.Place = PlaceFromName(v["name"].Str(st));
                        for (const auto& a : m_Airports)
                            if (a.Code == st)
                                m.Place = a.City;
                        if (v["temp"].IsNumber())
                            m.TempC = v["temp"].N;
                        m.Condition = DescribeWeather(v["wxString"].Str(), v["cover"].Str());
                        m.ConditionFr = DescribeWeather(v["wxString"].Str(), v["cover"].Str(), true);
                        m.Wx = v["wxString"].Str();
                        m.Cover = v["cover"].Str();
                        m.VisSm = v["visib"].Num(-1);
                        m.WindDir = (int)v["wdir"].Num(-1);
                        m.WindKt = (int)v["wspd"].Num(-1);
                        m.GustKt = (int)v["wgst"].Num(-1);
                        m.FltCat = v["fltCat"].Str();
                        m.ObsTime = v["obsTime"].Num(0);
                        list.push_back(m);
                        break;
                    }
                }
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Data = list;
                return true;
            }
        }
        Log(L"weather update failed: %s", r.Error.empty() ? L"bad data" : r.Error.c_str());
        return false;
    }

    void WeatherService::Run()
    {
        Config::Settings dummy;
        for (;;)
        {
            bool ok = FetchOnce(dummy);
            std::unique_lock<std::mutex> lock(m_Mutex);
            double wait = ok ? m_IntervalSec : 120;
            if (m_Cv.wait_for(lock, std::chrono::milliseconds((long long)(wait * 1000)), [this]
                              { return m_Stop; }))
                return;
        }
    }
}
