#include "Common.hpp"
#include "FlightAwareWeb.h"

#include "Utils/Json.h"

namespace Features::Flights
{
    std::vector<std::string> ParseAirportPageIdents(const std::string& html, const std::string& home)
    {
        // Each row links to its leg: /live/flight/PAG4310/history/20261130/1400Z/CYYB/CDT9
        static const std::string s_Marker = "href=\"/live/flight/";
        std::vector<std::string> idents;
        for (size_t at = html.find(s_Marker); at != std::string::npos; at = html.find(s_Marker, at + 1))
        {
            size_t start = at + s_Marker.size();
            size_t end = html.find('"', start);
            if (end == std::string::npos)
                break;
            std::vector<std::string> parts;
            std::string path = html.substr(start, end - start);
            for (size_t p = 0; p <= path.size();)
            {
                size_t slash = std::min(path.find('/', p), path.size());
                parts.push_back(ToUpperAscii(path.substr(p, slash - p)));
                p = slash + 1;
            }
            if (parts.size() < 6 || parts[1] != "HISTORY" || (parts[4] != home && parts[5] != home))
                continue;
            if (std::find(idents.begin(), idents.end(), parts[0]) == idents.end())
                idents.push_back(parts[0]);
        }
        return idents;
    }

    static std::wstring CityOf(const Json::Value& airport)
    {
        std::string place = airport["friendlyLocation"].Str(); // "North Bay, Canada"
        size_t comma = place.find(',');
        return Widen(ToUpperAscii(Trim(place.substr(0, comma))));
    }

    static double FirstTime(const Json::Value& times, const Json::Value& fallback, const char* key)
    {
        double t = times[key].Num(0);
        return t > 0 ? t : fallback[key].Num(0);
    }

    static bool ParseLeg(const Json::Value& x, const std::string& ident, const std::string& callsign, ProviderFlight& p)
    {
        p.Id = x["flightId"].Str();
        p.Ident = ident;
        p.Callsign = callsign;
        p.Origin = ToUpperAscii(x["origin"]["icao"].Str());
        p.Destination = ToUpperAscii(x["destination"]["icao"].Str());
        p.OriginCity = CityOf(x["origin"]);
        p.DestinationCity = CityOf(x["destination"]);
        p.AircraftType = ToUpperAscii(x["aircraftType"].Str(x["aircraft"]["type"].Str()));
        p.Registration = ToUpperAscii(x["aircraft"]["tail"].Str());

        // Gate times when FlightAware has them (it rarely does for Perimeter), else runway times.
        const Json::Value& gateOut = x["gateDepartureTimes"];
        const Json::Value& gateIn = x["gateArrivalTimes"];
        const Json::Value& off = x["takeoffTimes"];
        const Json::Value& on = x["landingTimes"];
        p.SchedOut = FirstTime(gateOut, off, "scheduled");
        p.EstOut = FirstTime(gateOut, off, "estimated");
        p.ActOut = FirstTime(off, gateOut, "actual"); // wheels-up first, like AeroAPI's actual_off
        p.SchedIn = FirstTime(gateIn, on, "scheduled");
        p.EstIn = FirstTime(gateIn, on, "estimated");
        p.ActIn = FirstTime(on, gateIn, "actual"); // touchdown first, like AeroAPI's actual_on

        p.Cancelled = x["cancelled"].Boolean(false);
        p.Diverted = x["diverted"].Boolean(false);
        p.Status = x["flightStatus"].Str();
        return !p.Id.empty() && !p.Origin.empty() && !p.Destination.empty() && (p.SchedOut > 0 || p.SchedIn > 0);
    }

    // The page's own data: <script>var trackpollBootstrap = {...};</script>. Returns the flight the
    // page is about (the leg flying now, or the latest one).
    static const Json::Value* PageFlight(const std::string& html, Json::Value& root, std::string* err)
    {
        static const std::string s_Marker = "var trackpollBootstrap";
        size_t at = html.find(s_Marker);
        size_t open = at == std::string::npos ? at : html.find('{', at);
        size_t close = open == std::string::npos ? open : html.find("</script>", open);
        if (close == std::string::npos)
        {
            if (err)
                *err = "no flight data on the page";
            return nullptr;
        }
        std::string json = html.substr(open, close - open);
        while (!json.empty() && (json.back() == ';' || isspace(static_cast<unsigned char>(json.back()))))
            json.pop_back();

        if (!Json::Parse(json, root, err))
            return nullptr;
        const Json::Value& flights = root["flights"];
        if (!flights.IsObject() || flights.Obj.empty())
        {
            if (err)
                *err = "no flights on the page";
            return nullptr;
        }
        return &flights.Obj.front().Value;
    }

    static double LegTime(const ProviderFlight& leg)
    {
        return leg.SchedOut > 0 ? leg.SchedOut : leg.SchedIn;
    }

    // The legs flown the same day under one flight number, chained airport to airport: PAG 4311
    // leaves the mine for Timmins, then carries on to North Bay and Toronto.
    static std::vector<std::string> TripStops(const std::vector<ProviderFlight>& legs, const ProviderFlight& leg)
    {
        static constexpr double MaxGapSec = 8 * 3600;
        static constexpr int MaxLegs = 6;

        std::vector<std::string> stops{leg.Origin, leg.Destination};
        auto add = [&](bool front, const std::string& code)
        {
            if (code != (front ? stops.front() : stops.back()))
                stops.insert(front ? stops.begin() : stops.end(), code);
        };

        const ProviderFlight* last = &leg;
        for (int n = 0; n < MaxLegs; ++n)
        {
            const ProviderFlight* next = nullptr;
            for (const auto& other : legs)
                if (!other.Cancelled && other.Origin == last->Destination && LegTime(other) > LegTime(*last) &&
                    LegTime(other) - LegTime(*last) < MaxGapSec && (!next || LegTime(other) < LegTime(*next)))
                    next = &other;
            if (!next)
                break;
            add(false, next->Destination);
            last = next;
        }

        const ProviderFlight* first = &leg;
        for (int n = 0; n < MaxLegs; ++n)
        {
            const ProviderFlight* before = nullptr;
            for (const auto& other : legs)
                if (!other.Cancelled && other.Destination == first->Origin && LegTime(other) < LegTime(*first) &&
                    LegTime(*first) - LegTime(other) < MaxGapSec && (!before || LegTime(other) > LegTime(*before)))
                    before = &other;
            if (!before)
                break;
            add(true, before->Origin);
            first = before;
        }
        return stops;
    }

    bool ParseFlightPageLegs(const std::string& html, const std::string& home, std::vector<ProviderFlight>& out, std::string* err)
    {
        Json::Value root;
        const Json::Value* flight = PageFlight(html, root, err);
        if (!flight)
            return false;

        const Json::Value& f = *flight;
        std::string ident = ToUpperAscii(f["ident"].Str());
        std::string callsign = ToUpperAscii(f["atcIdent"].Str(ident));
        const Json::Value& log = f["activityLog"]["flights"];

        std::vector<ProviderFlight> legs;
        for (size_t i = 0; i < log.Size(); ++i)
        {
            ProviderFlight p;
            if (ParseLeg(log[i], ident, callsign, p))
                legs.push_back(std::move(p));
        }

        out.clear();
        for (const auto& leg : legs)
        {
            if (leg.Origin != home && leg.Destination != home)
                continue;
            out.push_back(leg);
            out.back().Stops = TripStops(legs, leg);
        }
        return true;
    }

    // The track: [{"timestamp":1796047789,"coord":[-79.5287,47.5941],"alt":230,"gs":263}, ...]
    // with the altitude in hundreds of feet. Only a flight in the air to or from `home` counts.
    bool ParseFlightPagePosition(const std::string& html, const std::string& home, FlightPosition& out)
    {
        Json::Value root;
        const Json::Value* flight = PageFlight(html, root, nullptr);
        if (!flight)
            return false;

        const Json::Value& f = *flight;
        out = FlightPosition();
        out.Ident = ToUpperAscii(f["ident"].Str());
        out.Callsign = ToUpperAscii(f["atcIdent"].Str(out.Ident));
        out.Hex = ToLowerAscii(f["hexid"].Str());
        out.Type = ToUpperAscii(f["aircraft"]["type"].Str());
        out.Origin = ToUpperAscii(f["origin"]["icao"].Str());
        out.Destination = ToUpperAscii(f["destination"]["icao"].Str());
        if (f["flightStatus"].Str() != "airborne" || (out.Origin != home && out.Destination != home))
            return false;

        const Json::Value& track = f["track"];
        for (size_t i = 0; i < track.Size(); ++i)
        {
            const Json::Value& p = track[i];
            const Json::Value& coord = p["coord"];
            if (coord.Size() < 2 || p["timestamp"].Num(0) <= 0)
                continue;
            out.Track.push_back({coord[size_t(1)].Num(0), coord[size_t(0)].Num(0), p["timestamp"].Num(0), p["alt"].Num(0) * 100});
            out.Gs = p["gs"].Num(out.Gs);
        }
        if (out.Track.empty())
            return false;

        const TrailPoint& last = out.Track.back();
        out.Heading = f["heading"].Num(-1);
        if (out.Heading < 0 && out.Track.size() >= 2)
        {
            const TrailPoint& before = out.Track[out.Track.size() - 2];
            out.Heading = Geo::BearingDeg({before.Lat, before.Lon}, {last.Lat, last.Lon});
        }
        return true;
    }
}
