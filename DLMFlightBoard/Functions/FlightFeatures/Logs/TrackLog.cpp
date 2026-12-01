#include "Common.hpp"
#include "TrackLog.h"

#include "Utils/Csv.h"

namespace Features::Flights::TrackLogFile
{
    static std::wstring Path(const LocalDate& d)
    {
        wchar_t name[48];
        swprintf_s(name, L"logs\\tracks-%04d-%02d-%02d.csv", d.Year, d.Month, d.Day);
        return ExeDir() + name;
    }

    void Append(const std::string& key, const TrackLog& log, Geo::LL p)
    {
        std::wstring dir = ExeDir() + L"logs";
        CreateDirectoryW(dir.c_str(), nullptr);
        FILE* f = nullptr;
        if (_wfopen_s(&f, Path(LocalDateOf(AppClock::Now())).c_str(), L"ab") != 0 || !f)
            return;
        char row[256];
        sprintf_s(row, ",%s,%s,%.5f,%.5f\n", log.From.c_str(), log.To.c_str(), p.Lat, p.Lon);
        fputs((Csv::Field(key) + row).c_str(), f);
        fclose(f);
    }

    std::map<std::string, TrackLog> Read(const LocalDate& day)
    {
        std::map<std::string, TrackLog> out;
        std::string text;
        if (!ReadFileUtf8(Path(day), text))
            return out;
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t nl = text.find('\n', pos);
            std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
            pos = nl == std::string::npos ? text.size() : nl + 1;
            auto c = Csv::Split(line);
            if (c.size() < 5)
                continue;
            TrackLog& t = out[c[0]];
            t.From = c[1];
            t.To = c[2];
            t.Pts.push_back({atof(c[3].c_str()), atof(c[4].c_str())});
        }
        return out;
    }

    void Prune(double now)
    {
        WIN32_FIND_DATAW fd;
        std::wstring dir = ExeDir() + L"logs\\";
        HANDLE h = FindFirstFileW((dir + L"tracks-*.csv").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE)
            return;
        int cutoff = LocalDateOf(now - 30 * 86400.0).Key();
        do
        {
            LocalDate d;
            if (swscanf_s(fd.cFileName, L"tracks-%d-%d-%d.csv", &d.Year, &d.Month, &d.Day) == 3 && d.Key() < cutoff)
                DeleteFileW((dir + fd.cFileName).c_str());
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}
