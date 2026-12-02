#include "Common.hpp"
#include "Metars.h"

#include "FileManager/Settings.h"
#include "Network/Http.h"
#include "Utils/Json.h"

namespace Features::Weather::Metars
{
    // "2026-12-02T14:00:00Z" -> epoch, 0 if empty or bad.
    static double IsoUtc(const std::string& s)
    {
        tm t{};
        if (s.size() < 19 || sscanf_s(s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6)
            return 0;
        t.tm_year -= 1900;
        t.tm_mon -= 1;
        time_t e = _mkgmtime(&t);
        return e == (time_t)-1 ? 0 : static_cast<double>(e);
    }

    // A town with no airport weather report (Barrie): Environment Canada's city page. Temperature
    // and wind are what its station measured; it reports no sky, so the icon and words come from
    // the forecast for the coming hour.
    bool FetchCityPage(const Config::CityWeather& city, Metar& out)
    {
        const std::wstring url = L"https://api.weather.gc.ca/collections/citypageweather-realtime/items/" + Widen(city.Id) + L"?f=json";
        const Network::HttpResult r = Network::HttpGet(url, {}, 20000);
        if (!r.Ok)
        {
            Log(L"weather (%s): %s", city.City.c_str(), r.Error.c_str());
            return false;
        }

        Json::Value root;
        if (!Json::Parse(r.Body, root, nullptr))
            return false;
        const Json::Value& now = root["properties"]["currentConditions"];
        if (!now["temperature"]["value"]["en"].IsNumber())
            return false;

        out = Metar();
        out.Station = city.Id;
        out.Place = city.City;
        out.TempC = now["temperature"]["value"]["en"].N;
        out.WindKmh = static_cast<int>(std::lround(now["wind"]["speed"]["value"]["en"].Num(-1)));
        out.GustKmh = static_cast<int>(std::lround(now["wind"]["gust"]["value"]["en"].Num(-1)));
        out.ObsTime = IsoUtc(now["timestamp"]["en"].Str());

        const Json::Value& hours = root["properties"]["hourlyForecastGroup"]["hourlyForecasts"];
        if (hours.Size() > 0)
        {
            const Json::Value& hour = hours[size_t(0)];
            out.Condition = Widen(hour["condition"]["en"].Str());
            out.ConditionFr = Widen(hour["condition"]["fr"].Str());
            out.IconCode = static_cast<int>(hour["iconCode"]["value"].Num(-1));
        }
        return true;
    }
}
