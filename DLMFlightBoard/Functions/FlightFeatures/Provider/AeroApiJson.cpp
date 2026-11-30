#include "Common.hpp"
#include "AeroApi.h"

#include "Utils/Json.h"

namespace Features::Flights
{
    double ParseIsoUtc(const std::string& s)
    {
        if (s.size() < 19)
            return 0;
        tm t{};
        if (sscanf_s(s.c_str(), "%d-%d-%dT%d:%d:%d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min,
                     &t.tm_sec) != 6)
            return 0;
        t.tm_year -= 1900;
        t.tm_mon -= 1;
        time_t e = _mkgmtime(&t);
        return e == (time_t)-1 ? 0 : (double)e;
    }

    static std::string AirportCode(const Json::Value& a)
    {
        for (const char* k : {"code_icao", "code_lid", "code", "code_iata"})
        {
            std::string c = a[k].Str();
            if (!c.empty())
                return ToUpperAscii(c);
        }
        return {};
    }

    static double FirstTime(const Json::Value& f, std::initializer_list<const char*> keys)
    {
        for (const char* k : keys)
        {
            double t = ParseIsoUtc(f[k].Str());
            if (t > 0)
                return t;
        }
        return 0;
    }

    bool ParseAeroApiFlights(const std::string& body, std::vector<ProviderFlight>& out, std::string* err)
    {
        Json::Value root;
        if (!Json::Parse(body, root, err))
            return false;
        std::unordered_map<std::string, size_t> index;
        out.clear();
        bool sawList = false;
        // Later lists win: actual arrivals/departures carry more than the scheduled lists.
        for (const char* list : {"scheduled_arrivals", "scheduled_departures", "arrivals", "departures", "flights"})
        {
            const auto& arr = root[list];
            if (!arr.IsArray())
                continue;
            sawList = true;
            for (const auto& f : arr.Arr)
            {
                ProviderFlight p;
                p.Id = f["fa_flight_id"].Str();
                p.Ident = ToUpperAscii(f["ident"].Str());
                p.Callsign = ToUpperAscii(f["atc_ident"].Str());
                if (p.Callsign.empty())
                    p.Callsign = ToUpperAscii(f["ident_icao"].Str());
                if (p.Callsign.empty())
                    p.Callsign = p.Ident;
                p.Registration = ToUpperAscii(f["registration"].Str());
                p.AircraftType = ToUpperAscii(f["aircraft_type"].Str());
                p.Origin = AirportCode(f["origin"]);
                p.Destination = AirportCode(f["destination"]);
                p.OriginCity = Widen(ToUpperAscii(f["origin"]["city"].Str()));
                p.DestinationCity = Widen(ToUpperAscii(f["destination"]["city"].Str()));
                p.SchedOut = FirstTime(f, {"scheduled_out", "scheduled_off"});
                p.EstOut = FirstTime(f, {"estimated_out", "estimated_off"});
                p.ActOut = FirstTime(f, {"actual_off", "actual_out"});
                p.SchedIn = FirstTime(f, {"scheduled_in", "scheduled_on"});
                p.EstIn = FirstTime(f, {"estimated_in", "estimated_on"});
                p.ActIn = FirstTime(f, {"actual_on", "actual_in"});
                p.Cancelled = f["cancelled"].Boolean(false);
                p.Diverted = f["diverted"].Boolean(false);
                p.Progress = f["progress_percent"].IsNumber() ? (int)f["progress_percent"].N : -1;
                p.Status = f["status"].Str();
                if (p.Id.empty() || p.Origin.empty() || p.Destination.empty())
                    continue;
                if (p.SchedOut <= 0 && p.SchedIn <= 0)
                    continue;
                auto it = index.find(p.Id);
                if (it == index.end())
                {
                    index[p.Id] = out.size();
                    out.push_back(std::move(p));
                }
                else
                {
                    out[it->second] = std::move(p);
                }
            }
        }
        if (!sawList && err)
            *err = "no flight lists in response";
        return sawList;
    }
}
