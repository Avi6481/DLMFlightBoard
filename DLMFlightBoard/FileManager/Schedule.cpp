#include "Common.hpp"
#include "Schedule.h"
#include "Settings.h"

#include "Utils/Json.h"

namespace Config
{
    bool ParseSchedule(const std::string& text, Schedule& s, std::wstring& err)
    {
        Json::Value root;
        std::string perr;
        if (!Json::Parse(text, root, &perr))
        {
            err = L"schedule.json " + Widen(perr);
            return false;
        }
        Schedule out;
        out.Notice = Widen(root["notice"].Str());
        static const char* s_DayNames[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
        int index = 0;
        for (const auto& f : root["flights"].Arr)
        {
            ++index;
            ScheduledFlight sf;
            sf.Flight = Trim(f["flight"].Str());
            sf.From = ToUpperAscii(Trim(f["from"].Str()));
            sf.To = ToUpperAscii(Trim(f["to"].Str()));
            sf.DepMin = ParseClock(f["dep"].Str());
            sf.ArrMin = ParseClock(f["arr"].Str());
            if (sf.Flight.empty() || sf.From.empty() || sf.To.empty() || sf.DepMin < 0 || sf.ArrMin < 0)
            {
                err = L"schedule.json: flight #" + std::to_wstring(index) +
                      L" needs \"flight\", \"from\", \"to\", \"dep\" and \"arr\" (HH:MM)";
                return false;
            }
            if (sf.ArrMin < sf.DepMin)
                sf.ArrMin += 1440;
            for (auto& d : StringList(f["days"]))
            {
                std::string u = ToUpperAscii(d).substr(0, 3);
                for (int i = 0; i < 7; ++i)
                    if (u == s_DayNames[i])
                        sf.Days.push_back(i);
            }
            sf.Date = Trim(f["date"].Str());
            sf.Callsign = ToUpperAscii(Trim(f["callsign"].Str()));
            sf.Registration = ToUpperAscii(Trim(f["registration"].Str()));
            sf.Hex = Trim(f["hex"].Str());
            for (auto& c : sf.Hex)
                c = (char)tolower((unsigned char)c);
            sf.Aircraft = Widen(f["aircraft"].Str());
            sf.Op = Widen(f["operator"].Str());
            sf.Remark = Widen(f["remark"].Str());
            sf.Route = Widen(f["route"].Str());
            sf.Status = ToUpperAscii(Trim(f["status"].Str()));
            sf.EstDepMin = ParseClock(f["estDep"].Str());
            sf.EstArrMin = ParseClock(f["estArr"].Str());
            if (sf.EstDepMin >= 0 && sf.EstDepMin < sf.DepMin - 720)
                sf.EstDepMin += 1440;
            if (sf.EstArrMin >= 0 && sf.EstArrMin < sf.DepMin)
                sf.EstArrMin += 1440;
            sf.Inbound = Trim(f["inbound"].Str());
            out.Flights.push_back(std::move(sf));
        }
        s = std::move(out);
        return true;
    }

    bool LoadSchedule(const std::wstring& path, Schedule& s, std::wstring& err)
    {
        std::string text;
        if (!ReadFileUtf8(path, text))
        {
            err = L"schedule file not found: " + path;
            return false;
        }
        return ParseSchedule(text, s, err);
    }
}
