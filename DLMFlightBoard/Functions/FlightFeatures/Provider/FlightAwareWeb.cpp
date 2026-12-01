#include "Common.hpp"
#include "FlightAwareWeb.h"

#include "FileManager/Settings.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Functions/FlightFeatures/Traffic/Traffic.h"
#include "Network/Http.h"

namespace Features::Flights::FlightAwareWeb
{
    static std::mutex s_Mutex;
    static std::condition_variable s_Cv;
    static bool s_Stop = false;
    static bool s_CheckNow = false;
    static std::thread s_Thread;
    static std::vector<ProviderFlight> s_Data;
    static uint64_t s_Version = 0;
    static AeroApiHealth s_Health;
    static int s_UsageDay = 0;

    // Worker thread only.
    static std::map<std::string, std::vector<ProviderFlight>> s_Legs; // ident -> its legs at the mine
    static std::map<std::string, double> s_Fetched;                   // ident -> when its page was read
    static std::vector<std::string> s_Listed;                         // flights on the last airport page
    static double s_NextAirport = 0;

    static const wchar_t* s_Site = L"https://www.flightaware.com/live/";

    static bool Stopping(double seconds)
    {
        std::unique_lock<std::mutex> lock(s_Mutex);
        s_Cv.wait_for(lock, std::chrono::milliseconds(static_cast<long long>(seconds * 1000)), []
                      { return s_Stop || s_CheckNow; });
        return s_Stop;
    }

    static Network::HttpResult Get(const std::wstring& path)
    {
        Network::HttpResult r = Network::HttpGet(s_Site + path, {}, 20000);
        std::lock_guard<std::mutex> lock(s_Mutex);
        int day = LocalDateOf(AppClock::RealNow()).Key();
        if (s_UsageDay != day)
        {
            s_UsageDay = day;
            s_Health.CallsToday = 0;
        }
        ++s_Health.CallsToday;
        return r;
    }

    static bool Finished(const ProviderFlight& p, double now)
    {
        double arrival = std::max(p.SchedIn, p.EstIn);
        return p.ActIn > 0 || p.Cancelled || (arrival > 0 && now > arrival + 3 * 3600);
    }

    static double DepartureOf(const ProviderFlight& p)
    {
        return p.EstOut > 0 ? p.EstOut : p.SchedOut;
    }

    // From closeBeforeMin ahead of its departure time until FlightAware shows it in the air.
    // A flight still on the ground two hours after its time stops counting.
    static bool AboutToLeave(const ProviderFlight& p, double now)
    {
        double departure = DepartureOf(p);
        double before = Config::g_Settings.FlightawareWeb.CloseBeforeMin * 60;
        return !Finished(p, now) && p.ActOut <= 0 && departure > 0 && now >= departure - before &&
               now < departure + 2 * 3600;
    }

    static bool InTheAir(const ProviderFlight& p, double now)
    {
        return !Finished(p, now) && p.ActOut > 0;
    }

    // When a flight's page is read next: right away the first time; while it is about to take off
    // every closeIntervalMin (every adsbFastSec in the last minutes); in the air every adsbFastSec
    // around takeoff and landing and every adsbCruiseMin in between; every intervalMin when it
    // leaves within three hours; every three hours otherwise to catch schedule changes.
    static double NextFetch(const std::string& ident, double now)
    {
        auto fetched = s_Fetched.find(ident);
        if (fetched == s_Fetched.end())
            return 0;

        const Config::FlightAwareWebConfig& c = Config::g_Settings.FlightawareWeb;
        double interval = 3 * 3600;
        double next = 1e18;
        for (const ProviderFlight& p : s_Legs[ident])
        {
            if (Finished(p, now))
                continue;
            double departure = DepartureOf(p);
            // Around takeoff and landing the page is read as often as ADS-B is checked: it has the
            // position too. In cruise every adsbCruiseMin.
            bool fast = Traffic::CurrentPace() >= Traffic::Pace::Fast;
            if (AboutToLeave(p, now))
                interval = std::min(interval, fast ? c.AdsbFastSec : c.CloseIntervalMin * 60);
            else if (InTheAir(p, now))
                interval = std::min(interval, fast ? c.AdsbFastSec : c.AdsbCruiseMin * 60);
            else if (departure > 0 && departure < now + 3 * 3600)
                interval = std::min(interval, c.IntervalMin * 60);

            // Don't sleep through the start of the close checks.
            double closeStart = departure - c.CloseBeforeMin * 60;
            if (p.ActOut <= 0 && departure > 0 && closeStart > fetched->second)
                next = std::min(next, closeStart);
        }
        return std::min(next, fetched->second + interval);
    }

    static void SetError(const std::wstring& error)
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (error != s_Health.Error && !error.empty())
            Log(L"%s", error.c_str());
        s_Health.Error = error;
    }

    static void Publish(double now)
    {
        std::vector<ProviderFlight> list;
        for (auto it = s_Legs.begin(); it != s_Legs.end();)
        {
            std::vector<ProviderFlight>& legs = it->second;
            legs.erase(std::remove_if(legs.begin(), legs.end(), [now](const ProviderFlight& p)
                                      { return std::max(p.SchedIn, p.ActIn) < now - 18 * 3600; }),
                       legs.end());
            list.insert(list.end(), legs.begin(), legs.end());
            it = legs.empty() && now - s_Fetched[it->first] > 18 * 3600 ? s_Legs.erase(it) : std::next(it);
        }
        std::lock_guard<std::mutex> lock(s_Mutex);
        s_Data = std::move(list);
        ++s_Version;
        s_Health.LastOk = now;
    }

    static std::wstring Clock(double epoch)
    {
        return epoch > 0 ? FormatHHMM(epoch) : L"--:--";
    }

    static const wchar_t* StateOf(const ProviderFlight& p, double now)
    {
        if (p.Cancelled)
            return L"cancelled";
        if (p.ActIn > 0)
            return L"landed";
        if (Finished(p, now))
            return L"done";
        if (InTheAir(p, now))
            return L"in the air";
        if (AboutToLeave(p, now))
            return L"about to leave";
        return L"later";
    }

    static void TraceLegs(const std::string& ident, double now)
    {
        if (!Config::g_Settings.FlightawareWeb.Trace)
            return;
        for (const ProviderFlight& p : s_Legs[ident])
        {
            std::string trip;
            for (const std::string& stop : p.Stops)
                trip += (trip.empty() ? "" : "-") + stop;
            Log(L"[trace] FlightAware %S %S->%S: %s | out sched %s est %s act %s | in sched %s est %s act %s | %S | trip %S",
                ident.c_str(), p.Origin.c_str(), p.Destination.c_str(), StateOf(p, now), Clock(p.SchedOut).c_str(),
                Clock(p.EstOut).c_str(), Clock(p.ActOut).c_str(), Clock(p.SchedIn).c_str(), Clock(p.EstIn).c_str(),
                Clock(p.ActIn).c_str(), p.Status.c_str(), trip.c_str());
        }
        Log(L"[trace] FlightAware %S: next page at %s", ident.c_str(), Clock(NextFetch(ident, now)).c_str());
    }

    // FlightAware's latest track point becomes one more aircraft for the tracker, under the ADS-B
    // hex when ADS-B has already seen that callsign, so the two sources merge into one aircraft.
    static void FeedPosition(const std::string& html)
    {
        FlightPosition pos;
        if (!ParseFlightPagePosition(html, Config::g_Settings.HomeCode, pos))
            return;

        const TrailPoint& last = pos.Track.back();
        Aircraft a;
        a.Hex = pos.Hex;
        a.Callsign = pos.Callsign;
        if (a.Hex.empty())
            for (const Aircraft& seen : Traffic::Snapshot())
                if (NormalizeReg(seen.Callsign) == NormalizeReg(pos.Callsign))
                    a.Hex = seen.Hex;
        if (a.Hex.empty())
            a.Hex = "~" + ToLowerAscii(pos.Ident);
        a.Type = pos.Type;
        a.Lat = last.Lat;
        a.Lon = last.Lon;
        a.AltFt = last.Alt;
        a.Gs = pos.Gs;
        a.Track = pos.Heading;
        a.HasPos = a.HasAlt = a.HasGs = true;
        a.HasTrack = pos.Heading >= 0;
        a.PosTime = a.LastSeen = last.T;
        a.Trail.assign(pos.Track.begin(), pos.Track.end() - 1); // the path so far, for a new aircraft

        double now = AppClock::Now();
        if (Config::g_Settings.FlightawareWeb.Trace)
        {
            const Config::Airport* home = Config::g_Settings.Home();
            Log(L"[trace] FlightAware position %S (%S): %.0f NM from %S, %.0f ft, %.0f kt, heading %.0f, %.0f s old, %zu track points",
                pos.Callsign.c_str(), a.Hex.c_str(), home ? Geo::DistNm(a.Ll(), home->Ll()) : -1.0, Config::g_Settings.HomeCode.c_str(),
                a.AltFt, a.Gs, a.Track, now - last.T, pos.Track.size());
        }
        Traffic::Ingest({a}, L"FLIGHTAWARE", now);
    }

    static bool PollAirport()
    {
        const std::string& home = Config::g_Settings.HomeCode;
        Network::HttpResult page = Get(L"airport/" + Widen(home));
        if (!page.Ok)
        {
            SetError(L"FLIGHTAWARE UNREACHABLE");
            return false;
        }
        s_Listed = ParseAirportPageIdents(page.Body, home);
        if (Config::g_Settings.FlightawareWeb.Trace)
        {
            std::string list;
            for (const std::string& ident : s_Listed)
                list += (list.empty() ? "" : ", ") + ident;
            Log(L"[trace] FlightAware airport page %S: %S", home.c_str(), list.empty() ? "no flights" : list.c_str());
        }
        return true;
    }

    // Reads the page of every flight that is due. Returns how many were read.
    static int PollFlights()
    {
        const std::string& home = Config::g_Settings.HomeCode;

        // Flights listed at the mine now, plus ones already known that are still to come.
        std::vector<std::string> idents = s_Listed;
        for (const auto& kv : s_Legs)
            if (std::find(idents.begin(), idents.end(), kv.first) == idents.end())
                idents.push_back(kv.first);

        int read = 0;
        std::wstring error;
        for (const std::string& ident : idents)
        {
            double now = AppClock::RealNow();
            if (now < NextFetch(ident, now))
                continue;
            if (read > 0 && Stopping(2)) // go easy on the site
                return read;
            Network::HttpResult r = Get(L"flight/" + Widen(ident));
            ++read;
            s_Fetched[ident] = now; // a failed page waits for its next turn too
            std::vector<ProviderFlight> legs;
            std::string perr;
            if (!r.Ok || !ParseFlightPageLegs(r.Body, home, legs, &perr))
            {
                error = L"FLIGHTAWARE " + Widen(ToUpperAscii(r.Ok ? perr : Narrow(r.Error)));
                continue;
            }
            s_Legs[ident] = std::move(legs);
            TraceLegs(ident, now);
            FeedPosition(r.Body);
        }
        if (read > 0)
            SetError(error);
        return read;
    }

    static bool InActiveHours(double now)
    {
        const Config::FlightAwareWebConfig& c = Config::g_Settings.FlightawareWeb;
        int minutes = static_cast<int>((now - LocalEpoch(LocalDateOf(now), 0)) / 60.0);
        return minutes >= c.ActiveStartMin && minutes < c.ActiveEndMin;
    }

    // Wakes every 5 s: the airport page every intervalMin, each flight's page when it is due.
    static void Run()
    {
        const Config::FlightAwareWebConfig& c = Config::g_Settings.FlightawareWeb;
        for (;;)
        {
            double now = AppClock::RealNow();
            bool checkNow = false;
            {
                std::lock_guard<std::mutex> lock(s_Mutex);
                std::swap(checkNow, s_CheckNow);
            }
            if (checkNow)
            {
                // Everything due now: the airport page and every flight that isn't over yet.
                Log(L"FlightAware: checking now");
                s_NextAirport = 0;
                for (auto& kv : s_Legs)
                    for (const ProviderFlight& p : kv.second)
                        if (!Finished(p, now))
                            s_Fetched.erase(kv.first);
            }
            if (InActiveHours(now) || checkNow)
            {
                bool airport = false;
                if (now >= s_NextAirport)
                {
                    s_NextAirport = now + c.IntervalMin * 60;
                    airport = PollAirport();
                }
                int read = PollFlights();
                if (airport || read > 0)
                {
                    Publish(AppClock::RealNow());
                    std::lock_guard<std::mutex> lock(s_Mutex);
                    Log(L"FlightAware: %zu legs at %S, %d flight pages read (%d pages today)", s_Data.size(),
                        Config::g_Settings.HomeCode.c_str(), read, s_Health.CallsToday);
                }
            }
            if (Stopping(5))
                return;
        }
    }

    void Start()
    {
        Stop();
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_Stop = false;
            s_Health.Enabled = true;
        }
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

    void CheckNow()
    {
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            s_CheckNow = true;
        }
        s_Cv.notify_all();
    }

    AeroApiHealth Health()
    {
        std::lock_guard<std::mutex> lock(s_Mutex);
        return s_Health;
    }

    bool UpToDate(std::wstring* why)
    {
        double now = AppClock::RealNow();
        const Config::FlightAwareWebConfig& c = Config::g_Settings.FlightawareWeb;
        std::lock_guard<std::mutex> lock(s_Mutex);
        if (!s_Health.Enabled)
        {
            *why = L"FlightAware is off";
            return false;
        }
        // Out of date while it should be checking: don't trust it to say nothing is flying.
        if (InActiveHours(now) && (s_Health.LastOk <= 0 || now - s_Health.LastOk > 2 * c.IntervalMin * 60 + 120))
        {
            *why = s_Health.LastOk <= 0 ? L"FlightAware not read yet" : L"FlightAware out of date";
            return false;
        }
        return true;
    }

    void Tick()
    {
        static uint64_t s_Seen = 0;

        std::vector<ProviderFlight> flights;
        {
            std::lock_guard<std::mutex> lock(s_Mutex);
            if (s_Version == s_Seen)
                return;
            s_Seen = s_Version;
            flights = s_Data;
        }
        Tracker::SetProviderFlights(std::move(flights));
    }
}
