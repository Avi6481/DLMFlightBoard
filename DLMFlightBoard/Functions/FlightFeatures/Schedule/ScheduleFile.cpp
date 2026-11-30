#include "Common.hpp"
#include "ScheduleFile.h"

#include "FileManager/Schedule.h"
#include "Functions/FlightFeatures/Tracker/Tracker.h"
#include "Functions/Globals/Warnings.h"

namespace Features::Flights::ScheduleFile
{
    static std::wstring s_ConfigDir;
    static std::wstring s_Path;
    static FILETIME s_Time{};

    static void Reload(bool force)
    {
        FILETIME time{};
        if (!FileWriteTime(s_Path, time))
        {
            Warnings::Schedule = L"schedule.json not found in " + s_ConfigDir;
            return;
        }

        if (!force && CompareFileTime(&time, &s_Time) == 0)
            return;

        s_Time = time;
        Config::Schedule schedule;
        std::wstring err;
        if (Config::LoadSchedule(s_Path, schedule, err))
        {
            Tracker::SetSchedule(schedule);
            Warnings::Schedule.clear();
            Log(L"schedule loaded: %zu flights", schedule.Flights.size());
        }
        else
        {
            Warnings::Schedule = err + L" (still showing the last good schedule)";
            Log(L"schedule error: %s", err.c_str());
        }
    }

    void Load(const std::wstring& configDir)
    {
        s_ConfigDir = configDir;
        s_Path = configDir + L"\\schedule.json";
        Reload(true);
    }

    void Tick(double now)
    {
        static double s_Next = 0;

        if (now < s_Next)
            return;

        Reload(false);
        s_Next = now + 3;
    }
}
