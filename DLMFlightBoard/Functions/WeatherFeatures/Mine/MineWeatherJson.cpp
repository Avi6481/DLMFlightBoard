#include "Common.hpp"
#include "MineWeather.h"

#include "FileManager/Settings.h"
#include "Utils/Json.h"

namespace Features::Weather::Mine
{
    // "2026-11-30T17:00:00.000Z" -> epoch, 0 if empty or bad.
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

    // Environment Canada gives most values in both languages: {"en": ..., "fr": ...}.
    static const Json::Value& En(const Json::Value& v)
    {
        return v["en"];
    }

    // GeoMet swob-realtime: {"features":[{"geometry":{"coordinates":[lon,lat,elev]},
    // "properties":{"stn_nam-value":"Kesagami","date_tm-value":"...","air_temp":-5.4,
    // "avg_wnd_spd_10m_pst10mts":14.6,"max_wnd_spd_10m_pst1hr":37.9,"avg_wnd_dir_10m_pst10mts":312,"rel_hum":79}}]}
    bool ParseObservation(const std::string& body, Observation& out, std::string* err)
    {
        Json::Value root;
        if (!Json::Parse(body, root, err))
            return false;
        const Json::Value& features = root["features"];
        if (features.Size() == 0)
        {
            if (err)
                *err = "no reading from the station";
            return false;
        }

        const Json::Value& f = features[size_t(0)];
        const Json::Value& p = f["properties"];
        out = Observation();
        out.Station = Widen(p["stn_nam-value"].Str());
        out.Time = IsoUtc(p["date_tm-value"].Str());
        if (p["air_temp"].IsNumber())
            out.TempC = p["air_temp"].N;
        out.WindKmh = p["avg_wnd_spd_10m_pst10mts"].Num(-1);
        out.GustKmh = p["max_wnd_spd_10m_pst1hr"].Num(-1);
        out.WindDir = static_cast<int>(p["avg_wnd_dir_10m_pst10mts"].Num(-1));
        out.Humidity = static_cast<int>(p["rel_hum"].Num(-1));

        const Json::Value& coords = f["geometry"]["coordinates"];
        const Config::Airport* home = Config::g_Settings.Home();
        if (home && coords.Size() >= 2)
            out.DistKm = Geo::DistNm({coords[size_t(1)].Num(0), coords[size_t(0)].Num(0)}, home->Ll()) * 1.852;
        return out.Time > 0;
    }

    // GeoMet citypageweather-realtime item: {"properties":{"name":{"en":"Cochrane"},"lastUpdated":"...",
    // "forecastGroup":{"forecasts":[{"period":{"textForecastName":{"en":"Tonight","fr":"Ce soir et cette nuit"}},
    // "abbreviatedForecast":{"icon":{"value":38},"textSummary":{"en":"Chance of flurries","fr":"..."}},
    // "temperatures":{"temperature":[{"class":{"en":"low"},"value":{"en":-13}}]},
    // "windChill":{"calculated":{"en":"-16"}}}]},"riseSet":{"sunrise":{"en":"..."},"sunset":{"en":"..."}}}}
    bool ParseForecast(const std::string& body, Forecast& out, std::string* err)
    {
        Json::Value root;
        if (!Json::Parse(body, root, err))
            return false;
        const Json::Value& p = root["properties"];
        const Json::Value& forecasts = p["forecastGroup"]["forecasts"];
        if (forecasts.Size() == 0)
        {
            if (err)
                *err = "no forecast";
            return false;
        }

        out = Forecast();
        out.Place = Widen(En(p["name"]).Str());
        out.Updated = IsoUtc(p["lastUpdated"].Str());
        out.Sunrise = IsoUtc(En(p["riseSet"]["sunrise"]).Str());
        out.Sunset = IsoUtc(En(p["riseSet"]["sunset"]).Str());

        for (size_t i = 0; i < forecasts.Size(); ++i)
        {
            const Json::Value& f = forecasts[i];
            Period period;
            period.NameEn = Widen(En(f["period"]["textForecastName"]).Str());
            period.NameFr = Widen(f["period"]["textForecastName"]["fr"].Str());
            const Json::Value& abbreviated = f["abbreviatedForecast"];
            period.SummaryEn = Widen(En(abbreviated["textSummary"]).Str());
            period.SummaryFr = Widen(abbreviated["textSummary"]["fr"].Str());
            period.Icon = static_cast<int>(abbreviated["icon"]["value"].Num(-1));

            const Json::Value& temperatures = f["temperatures"]["temperature"];
            if (temperatures.Size() > 0)
            {
                const Json::Value& t = temperatures[size_t(0)];
                period.High = En(t["class"]).Str() != "low";
                if (En(t["value"]).IsNumber())
                    period.TempC = En(t["value"]).N;
            }
            std::string chill = En(f["windChill"]["calculated"]).Str();
            if (!chill.empty())
                period.WindChill = atof(chill.c_str());

            if (!period.NameEn.empty())
                out.Periods.push_back(std::move(period));
        }

        // "hourlyForecastGroup":{"hourlyForecasts":[{"timestamp":"2026-11-30T18:00:00Z",
        // "temperature":{"value":{"en":-4}},"iconCode":{"value":8},"lop":{"value":{"en":40}}}]}
        const Json::Value& hours = p["hourlyForecastGroup"]["hourlyForecasts"];
        for (size_t i = 0; i < hours.Size(); ++i)
        {
            const Json::Value& h = hours[i];
            Hour hour;
            hour.Time = IsoUtc(h["timestamp"].Str());
            if (En(h["temperature"]["value"]).IsNumber())
                hour.TempC = En(h["temperature"]["value"]).N;
            hour.Icon = static_cast<int>(h["iconCode"]["value"].Num(-1));
            hour.Pop = static_cast<int>(En(h["lop"]["value"]).Num(-1));
            if (hour.Time > 0)
                out.Hours.push_back(hour);
        }
        return !out.Periods.empty();
    }
}
