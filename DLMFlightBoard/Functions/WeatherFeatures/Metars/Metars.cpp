#include "Common.hpp"
#include "Metars.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Tracker/FlightText.h"
#include "Network/Http.h"
#include "UI/Core/Units.h"
#include "Utils/Json.h"

namespace Features::Weather::Metars
{
    std::vector<Metar> Stations;

    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static std::thread s_Thread;
    static std::vector<Metar> s_Data;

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

    bool FetchOnce()
    {
        const Config::Settings& settings = Config::g_Settings;

        std::wstring ids;
        for (const auto& st : settings.WeatherStations)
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
                for (const auto& st : settings.WeatherStations)
                {
                    for (const auto& v : root.Arr)
                    {
                        if (ToUpperAscii(v["icaoId"].Str()) != st)
                            continue;
                        Metar m;
                        m.Station = st;
                        m.Place = PlaceFromName(v["name"].Str(st));
                        for (const auto& a : settings.Airports)
                            if (a.Code == st)
                                m.Place = a.City;
                        if (v["temp"].IsNumber())
                            m.TempC = v["temp"].N;
                        m.Condition = DescribeWeather(v["wxString"].Str(), v["cover"].Str());
                        m.ConditionFr = DescribeWeather(v["wxString"].Str(), v["cover"].Str(), true);
                        m.Wx = v["wxString"].Str();
                        m.Cover = v["cover"].Str();
                        m.VisSm = v["visib"].Num(-1);
                        m.WindDir = static_cast<int>(v["wdir"].Num(-1));
                        m.WindKt = static_cast<int>(v["wspd"].Num(-1));
                        m.GustKt = static_cast<int>(v["wgst"].Num(-1));
                        m.FltCat = v["fltCat"].Str();
                        m.ObsTime = v["obsTime"].Num(0);
                        list.push_back(m);
                        break;
                    }
                }
                std::lock_guard<std::mutex> lock(s_Mutex);
                s_Data = list;
                return true;
            }
        }
        Log(L"weather update failed: %s", r.Error.empty() ? L"bad data" : r.Error.c_str());
        return false;
    }

    static void Run()
    {
        for (;;)
        {
            bool ok = FetchOnce();
            std::unique_lock<std::mutex> lock(s_Mutex);
            double wait = ok ? Config::g_Settings.WeatherIntervalMin * 60 : 120;
            if (s_Cv.wait_for(lock, std::chrono::milliseconds(static_cast<long long>(wait * 1000)), []
                              { return s_Stop; }))
                return;
        }
    }

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = false;
        }
        if (!Config::g_Settings.WeatherEnabled || Config::g_Settings.WeatherStations.empty())
            return;
        s_Thread = std::thread(Run);
    }

    void Stop()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = true;
        }
        s_Cv.notify_all();
        if (s_Thread.joinable())
            s_Thread.join();
    }

    void Refresh()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        Stations = s_Data;
    }

    void Tick(double now)
    {
        static double s_Next = 0;

        if (now < s_Next)
            return;

        Refresh();
        s_Next = now + 5;
    }

    bool IsDay(const Metar& metar, double now)
    {
        const Config::Airport* airport = Config::g_Settings.FindAirport(metar.Station);
        if (!airport || !airport->HasCoords)
            airport = Config::g_Settings.Home();

        return !airport || Geo::SunElevationDeg(airport->Ll(), now) > -0.83;
    }

    std::wstring Temperature(const Metar& metar)
    {
        if (metar.TempC <= -200)
            return L"—";

        int degrees = static_cast<int>(std::lround(metar.TempC));
        return (degrees < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(degrees)) + L"°";
    }

    std::wstring Wind(const Metar& metar)
    {
        if (metar.WindKt < 0)
            return L"";

        if (metar.WindKt == 0)
            return Lang::T(L"calm", L"calme");

        int kmh = UI::Units::KmhFromKnots(metar.WindKt);
        int gust = metar.GustKt > 0 ? UI::Units::KmhFromKnots(metar.GustKt) : 0;
        return std::to_wstring(kmh) + (gust > kmh ? L"–" + std::to_wstring(gust) : L"") + L" km/h";
    }

    std::wstring Condition(const Metar& metar)
    {
        const std::wstring& condition = Lang::Fr() && !metar.ConditionFr.empty() ? metar.ConditionFr : metar.Condition;
        if (condition.empty())
            return L"";

        return Lang::Fr() ? Lang::SentenceCase(condition) : Flights::TitleCase(condition);
    }
}
