#include "Core/Flights/AeroApi.h"

#include <ctime>
#include <unordered_map>

#include "Core/Common/Common.h"
#include "Core/Network/Http.h"
#include "Core/Common/Json.h"

namespace Core::Flights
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

    static std::string IsoUtc(double epoch)
    {
        time_t t = (time_t)epoch;
        tm g{};
        gmtime_s(&g, &t);
        char buf[32];
        strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &g);
        return buf;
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

    // ------------------------------------------------------------------ poller

    void AeroApiPoller::Start(const Config::Settings& s)
    {
        Stop();
        m_Cfg = s;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = false;
            m_Health.Enabled = s.Aeroapi.Enabled;
            m_Health.Budget = s.Aeroapi.MaxCallsPerDay;
        }
        if (!s.Aeroapi.Enabled)
            return;
        // Remember today's call count across restarts so the daily budget holds.
        std::string text;
        if (ReadFileUtf8(ExeDir() + L"logs\\aeroapi-usage.txt", text))
        {
            int day = 0, count = 0;
            double last = 0;
            if (sscanf_s(text.c_str(), "%d %d %lf", &day, &count, &last) >= 2 && day == LocalDateOf(AppClock::RealNow()).Key())
            {
                m_UsageDay = day;
                m_Health.CallsToday = count;
                m_LastCall = last;
            }
        }
        m_Thread = std::thread(&AeroApiPoller::Run, this);
    }

    void AeroApiPoller::Stop()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stop = true;
        }
        m_Cv.notify_all();
        if (m_Thread.joinable())
            m_Thread.join();
    }

    bool AeroApiPoller::LoadFile(const std::wstring& path, std::wstring& err)
    {
        std::string body;
        if (!ReadFileUtf8(path, body))
        {
            err = L"cannot read " + path;
            return false;
        }
        std::vector<ProviderFlight> list;
        std::string perr;
        if (!ParseAeroApiFlights(body, list, &perr))
        {
            err = Widen(perr);
            return false;
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Data = std::move(list);
        ++m_Version;
        m_Health.Enabled = true;
        m_Health.LastOk = AppClock::Now();
        return true;
    }

    bool AeroApiPoller::Take(uint64_t& version, std::vector<ProviderFlight>& out) const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (m_Version == version)
            return false;
        version = m_Version;
        out = m_Data;
        return true;
    }

    AeroApiHealth AeroApiPoller::Health() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Health;
    }

    void AeroApiPoller::SaveUsage()
    {
        std::wstring dir = ExeDir() + L"logs";
        CreateDirectoryW(dir.c_str(), nullptr);
        FILE* f = nullptr;
        if (_wfopen_s(&f, (dir + L"\\aeroapi-usage.txt").c_str(), L"w") == 0 && f)
        {
            fprintf(f, "%d %d %.0f\n", m_UsageDay, m_Health.CallsToday, m_LastCall);
            fclose(f);
        }
    }

    bool AeroApiPoller::FetchOnce()
    {
        double now = AppClock::RealNow();
        std::wstring url = L"https://aeroapi.flightaware.com/aeroapi/airports/" + Widen(m_Cfg.HomeCode) +
                           L"/flights?start=" + Widen(IsoUtc(now - 8 * 3600)) + L"&end=" + Widen(IsoUtc(now + 20 * 3600));
        Network::HttpResult r = Network::HttpGet(url, {{L"x-apikey", m_Cfg.Aeroapi.ApiKey}}, 20000);
        std::vector<ProviderFlight> list;
        std::string perr;
        std::lock_guard<std::mutex> lock(m_Mutex);
        if (!r.Ok)
        {
            m_Health.Error = r.Status == 401 || r.Status == 403 ? L"AeroAPI key rejected" : L"AeroAPI " + r.Error;
            Log(L"%s", m_Health.Error.c_str());
            return false;
        }
        if (!ParseAeroApiFlights(r.Body, list, &perr))
        {
            m_Health.Error = L"AeroAPI bad data: " + Widen(perr);
            return false;
        }
        m_Data = std::move(list);
        ++m_Version;
        m_Health.LastOk = now;
        m_Health.Error.clear();
        Log(L"AeroAPI: %zu flights for %S (call %d of %d today)", m_Data.size(), m_Cfg.HomeCode.c_str(), m_Health.CallsToday,
            m_Health.Budget);
        return true;
    }

    void AeroApiPoller::Run()
    {
        const Config::AeroApiConfig& c = m_Cfg.Aeroapi;
        double interval = (c.ActiveEndMin - c.ActiveStartMin) * 60.0 / std::max(1, c.MaxCallsPerDay);
        for (;;)
        {
            double now = AppClock::RealNow();
            LocalDate d = LocalDateOf(now);
            int minutes = (int)((now - LocalEpoch(d, 0)) / 60.0);
            bool callNow = false;
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                if (m_UsageDay != d.Key())
                {
                    m_UsageDay = d.Key();
                    m_Health.CallsToday = 0;
                }
                bool active = minutes >= c.ActiveStartMin && minutes < c.ActiveEndMin;
                if (active && m_Health.CallsToday < c.MaxCallsPerDay && now - m_LastCall >= interval - 1)
                {
                    callNow = true;
                    ++m_Health.CallsToday;
                    m_LastCall = now;
                }
            }
            if (callNow)
            {
                FetchOnce();
                std::lock_guard<std::mutex> lock(m_Mutex);
                SaveUsage();
            }
            std::unique_lock<std::mutex> lock(m_Mutex);
            if (m_Cv.wait_for(lock, std::chrono::seconds(30), [this]
                              { return m_Stop; }))
                return;
        }
    }
}
