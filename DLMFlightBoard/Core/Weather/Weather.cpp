#include "Core/Weather/Weather.h"

#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Weather
{

std::wstring DescribeWeather(const std::string& wx, const std::string& cover, bool fr) {
    // Use the first (most significant) group of the METAR weather string.
    std::string g = wx.substr(0, wx.find(' '));
    if (!g.empty()) {
        int intensity = 0;  // -1 light, +1 heavy
        if (g[0] == '-') { intensity = -1; g = g.substr(1); }
        else if (g[0] == '+') { intensity = 1; g = g.substr(1); }
        if (g.rfind("VC", 0) == 0) g = g.substr(2);
        // French adjectives follow the noun and agree with it: f = feminine, p = plural.
        struct { const char* code; const wchar_t* en; const wchar_t* fr; const char* agree; } table[] = {
            {"TSRA", L"THUNDERSTORM", L"ORAGE", "m"}, {"TS", L"THUNDERSTORM", L"ORAGE", "m"},
            {"FZRA", L"FREEZING RAIN", L"PLUIE VERGLAÇANTE", "f"}, {"FZDZ", L"FREEZING DRIZZLE", L"BRUINE VERGLAÇANTE", "f"},
            {"FZFG", L"FREEZING FOG", L"BROUILLARD GIVRANT", "m"}, {"BLSN", L"BLOWING SNOW", L"POUDRERIE", "f"},
            {"DRSN", L"DRIFTING SNOW", L"POUDRERIE BASSE", "f"}, {"SHSN", L"SNOW SHOWERS", L"AVERSES DE NEIGE", "fp"},
            {"SHRA", L"SHOWERS", L"AVERSES", "fp"}, {"RASN", L"RAIN AND SNOW", L"PLUIE ET NEIGE", "f"},
            {"SNRA", L"SNOW AND RAIN", L"NEIGE ET PLUIE", "f"}, {"SN", L"SNOW", L"NEIGE", "f"},
            {"RA", L"RAIN", L"PLUIE", "f"}, {"DZ", L"DRIZZLE", L"BRUINE", "f"}, {"PL", L"ICE PELLETS", L"GRÉSIL", "m"},
            {"GR", L"HAIL", L"GRÊLE", "f"}, {"GS", L"SMALL HAIL", L"PETITE GRÊLE", "f"},
            {"SG", L"SNOW GRAINS", L"NEIGE EN GRAINS", "f"}, {"IC", L"ICE CRYSTALS", L"CRISTAUX DE GLACE", "mp"},
            {"UP", L"PRECIPITATION", L"PRÉCIPITATIONS", "fp"}, {"FG", L"FOG", L"BROUILLARD", "m"},
            {"BR", L"MIST", L"BRUME", "f"}, {"HZ", L"HAZE", L"BRUME SÈCHE", "f"}, {"FU", L"SMOKE", L"FUMÉE", "f"},
            {"SH", L"SHOWERS", L"AVERSES", "fp"},
        };
        for (const auto& t : table)
            if (g.rfind(t.code, 0) == 0) {
                // "LIGHT MIST" reads oddly; intensity only applies to precipitation.
                bool precip = g != "BR" && g != "FG" && g != "HZ" && g != "FU" && g.rfind("FZFG", 0) != 0;
                if (!precip) intensity = 0;
                if (!fr) return std::wstring(intensity < 0 ? L"LIGHT " : intensity > 0 ? L"HEAVY " : L"") + t.en;
                std::string a = t.agree;
                bool f = a[0] == 'f', p = a.size() > 1;
                std::wstring adj = intensity < 0 ? (p ? L" FAIBLES" : L" FAIBLE")
                                   : intensity > 0 ? (f ? (p ? L" FORTES" : L" FORTE") : (p ? L" FORTS" : L" FORT"))
                                                   : L"";
                return t.fr + adj;
            }
    }
    if (cover == "CLR" || cover == "SKC" || cover == "CAVOK" || cover == "NSC") return fr ? L"DÉGAGÉ" : L"CLEAR";
    if (cover == "FEW") return fr ? L"PEU NUAGEUX" : L"MOSTLY CLEAR";
    if (cover == "SCT") return fr ? L"PARTIELLEMENT NUAGEUX" : L"PARTLY CLOUDY";
    if (cover == "BKN") return fr ? L"GÉNÉRALEMENT NUAGEUX" : L"MOSTLY CLOUDY";
    if (cover == "OVC") return fr ? L"COUVERT" : L"OVERCAST";
    if (cover == "OVX") return fr ? L"CIEL OBSCURCI" : L"OBSCURED";
    return L"";
}

static std::wstring PlaceFromName(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (c == '/' || c == ',' || c == '(') break;
        out += c;
    }
    out = Trim(out);
    // Drop trailing words like "Arpt" / "Intl" / "Airport".
    for (const char* tail : {" Arpt", " Airport", " Intl", " Rgnl", " Muni"}) {
        size_t p = out.find(tail);
        if (p != std::string::npos) out = out.substr(0, p);
    }
    return Widen(ToUpperAscii(Trim(out)));
}

void WeatherService::Start(const Config::Settings& s) {
    Stop();
    stations_ = s.weatherStations;
    airports_ = s.airports;
    intervalSec_ = s.weatherIntervalMin * 60;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    if (!s.weatherEnabled || stations_.empty()) return;
    thread_ = std::thread(&WeatherService::Run, this);
}

void WeatherService::Stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void WeatherService::SetStatic(const std::vector<Metar>& m) {
    std::lock_guard<std::mutex> lock(mutex_);
    data_ = m;
}

std::vector<Metar> WeatherService::Snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return data_;
}

bool WeatherService::FetchOnce(const Config::Settings& s) {
    if (stations_.empty()) {
        stations_ = s.weatherStations;
        airports_ = s.airports;
    }
    std::wstring ids;
    for (const auto& st : stations_) ids += (ids.empty() ? L"" : L",") + Widen(st);
    std::wstring url = L"https://aviationweather.gov/api/data/metar?format=json&ids=" + ids;
    Network::HttpResult r = Network::HttpGet(url, {}, 20000);
    if (r.ok) {
        Json::Value root;
        std::string err;
        if (Json::Parse(r.body, root, &err) && root.isArray()) {
            std::vector<Metar> list;
            for (const auto& st : stations_) {
                for (const auto& v : root.arr) {
                    if (ToUpperAscii(v["icaoId"].str()) != st) continue;
                    Metar m;
                    m.station = st;
                    m.place = PlaceFromName(v["name"].str(st));
                    for (const auto& a : airports_)
                        if (a.code == st) m.place = a.city;
                    if (v["temp"].isNumber()) m.tempC = v["temp"].n;
                    m.condition = DescribeWeather(v["wxString"].str(), v["cover"].str());
                    m.conditionFr = DescribeWeather(v["wxString"].str(), v["cover"].str(), true);
                    m.wx = v["wxString"].str();
                    m.cover = v["cover"].str();
                    m.visSm = v["visib"].num(-1);
                    m.windDir = (int)v["wdir"].num(-1);
                    m.windKt = (int)v["wspd"].num(-1);
                    m.gustKt = (int)v["wgst"].num(-1);
                    m.fltCat = v["fltCat"].str();
                    m.obsTime = v["obsTime"].num(0);
                    list.push_back(m);
                    break;
                }
            }
            std::lock_guard<std::mutex> lock(mutex_);
            data_ = list;
            return true;
        }
    }
    Log(L"weather update failed: %s", r.error.empty() ? L"bad data" : r.error.c_str());
    return false;
}

void WeatherService::Run() {
    Config::Settings dummy;
    for (;;) {
        bool ok = FetchOnce(dummy);
        std::unique_lock<std::mutex> lock(mutex_);
        double wait = ok ? intervalSec_ : 120;
        if (cv_.wait_for(lock, std::chrono::milliseconds((long long)(wait * 1000)), [this] { return stop_; })) return;
    }
}
}
