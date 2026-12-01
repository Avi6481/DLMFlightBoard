#include "Common.hpp"
#include "FlightLog.h"

#include "Utils/Csv.h"

namespace Features::Flights::FlightLog
{
    static std::wstring Path()
    {
        return ExeDir() + L"logs\\flights.csv";
    }

    void Append(const FlightState& s)
    {
        if (s.ArrivalTimeUnknown)
            return; // nothing reliable to record
        std::wstring dir = ExeDir() + L"logs";
        CreateDirectoryW(dir.c_str(), nullptr);
        std::wstring path = Path();
        bool fresh = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"ab") != 0 || !f)
            return;
        if (fresh)
            fputs("date,flight,from,to,aircraft,registration,sched_dep,actual_dep,sched_arr,actual_arr,"
                  "arrival_delay_min,result,source\n",
                  f);
        char date[16];
        sprintf_s(date, "%04d-%02d-%02d", s.Date.Year, s.Date.Month, s.Date.Day);
        auto hm = [](double e)
        { return e > 0 ? Narrow(FormatHHMM(e)) : std::string(); };
        bool cancelled = s.Phase == Phase::Cancelled;
        std::string delay = cancelled ? "" : std::to_string(static_cast<long long>(std::llround((s.ActualArr - s.SchedArr) / 60.0)));
        std::string source = cancelled ? "schedule" : (s.ArrivalEstimated ? "estimated" : "ads-b");
        std::string row = std::string(date) + "," + Csv::Field(s.Def.Flight) + "," + s.Def.From + "," + s.Def.To + "," +
                          Csv::Field(Narrow(s.Def.Aircraft)) + "," + Csv::Field(s.Def.Registration) + "," + hm(s.SchedDep) +
                          "," + (cancelled ? "" : hm(s.ActualDep)) + "," + hm(s.SchedArr) + "," +
                          (cancelled ? "" : hm(s.ActualArr)) + "," + delay + "," + (cancelled ? "CANCELLED" : "LANDED") +
                          "," + source + "\n";
        fputs(row.c_str(), f);
        fclose(f);
    }

    std::map<std::string, RestoredFlight> Read(double now)
    {
        std::map<std::string, RestoredFlight> out;
        std::string text;
        if (!ReadFileUtf8(Path(), text))
            return out;
        LocalDate today = LocalDateOf(now), yesterday = LocalDateOf(now - 86400);
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t nl = text.find('\n', pos);
            std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
            pos = nl == std::string::npos ? text.size() : nl + 1;
            auto c = Csv::Split(line);
            if (c.size() < 12)
                continue;
            LocalDate d;
            if (sscanf_s(c[0].c_str(), "%d-%d-%d", &d.Year, &d.Month, &d.Day) != 3)
                continue;
            if (d.Key() != today.Key() && d.Key() != yesterday.Key())
                continue;
            RestoredFlight r;
            r.Cancelled = c[11] == "CANCELLED";
            r.Estimated = c.size() > 12 && c[12] == "estimated";
            int dep = Config::ParseClock(c[7]), arr = Config::ParseClock(c[9]);
            if (dep >= 0)
                r.ActualDep = LocalEpoch(d, dep);
            if (arr >= 0)
                r.ActualArr = LocalEpoch(d, arr < dep ? arr + 1440 : arr);
            char key[64];
            sprintf_s(key, "|%04d%02d%02d", d.Year, d.Month, d.Day);
            out[c[1] + key] = r;
        }
        return out;
    }
}
