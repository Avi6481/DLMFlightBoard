#include "Common.hpp"
#include "AdsbJson.h"

#include "Utils/Json.h"

namespace Features::Flights
{
    bool ParseAdsbJson(const std::string& body, double now, std::vector<Aircraft>& out, std::string* err)
    {
        Json::Value root;
        if (!Json::Parse(body, root, err))
            return false;
        // ADSBx v2 / adsb.lol use "ac"; a local readsb/dump1090 aircraft.json uses "aircraft".
        const Json::Value* list = &root["ac"];
        if (!list->IsArray())
            list = &root["aircraft"];
        if (!list->IsArray())
        {
            if (err)
                *err = "no 'ac' or 'aircraft' array in response";
            return false;
        }
        out.clear();
        out.reserve(list->Arr.size());
        for (const auto& v : list->Arr)
        {
            Aircraft a;
            a.Hex = v["hex"].Str();
            if (a.Hex.empty())
                continue;
            for (auto& c : a.Hex)
                c = (char)tolower((unsigned char)c);
            if (a.Hex[0] == '~')
                continue; // TIS-B/anonymous tracks without a stable address
            a.Callsign = ToUpperAscii(Trim(v["flight"].Str()));
            a.Reg = ToUpperAscii(Trim(v["r"].Str()));
            a.Type = ToUpperAscii(Trim(v["t"].Str()));
            double seen = v["seen"].Num(0);
            a.LastSeen = now - seen;

            const auto& alt = v["alt_baro"];
            if (alt.IsString() && alt.S == "ground")
            {
                a.OnGround = true;
                a.HasAlt = false;
            }
            else if (alt.IsNumber())
            {
                a.AltFt = alt.N;
                a.HasAlt = true;
            }
            else if (v["alt_geom"].IsNumber())
            {
                a.AltFt = v["alt_geom"].N;
                a.HasAlt = true;
            }
            if (v["gs"].IsNumber())
            {
                a.Gs = v["gs"].N;
                a.HasGs = true;
            }
            if (v["track"].IsNumber())
            {
                a.Track = v["track"].N;
                a.HasTrack = true;
            }
            else if (v["true_heading"].IsNumber())
            {
                a.Track = v["true_heading"].N;
                a.HasTrack = true;
            }
            a.VsFpm = v["baro_rate"].Num(v["geom_rate"].Num(0));

            if (v["lat"].IsNumber() && v["lon"].IsNumber())
            {
                a.Lat = v["lat"].N;
                a.Lon = v["lon"].N;
                a.HasPos = true;
                a.PosTime = now - v["seen_pos"].Num(seen);
            }
            else if (v["lastPosition"].IsObject())
            {
                const auto& lp = v["lastPosition"];
                a.Lat = lp["lat"].Num();
                a.Lon = lp["lon"].Num();
                a.HasPos = lp["lat"].IsNumber();
                a.PosTime = now - lp["seen_pos"].Num(60);
            }
            out.push_back(std::move(a));
        }
        return true;
    }
}
