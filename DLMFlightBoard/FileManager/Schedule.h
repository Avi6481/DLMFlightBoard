#pragma once

// Config\schedule.json: the optional list of flights (reloaded whenever the file is saved).
namespace Config
{
    struct ScheduledFlight
    {
        std::string Flight;           // display id, e.g. "DLM 201"
        std::string From, To;         // airport codes
        int DepMin = -1, ArrMin = -1; // local minutes after midnight (arr may exceed 1440)
        std::vector<int> Days;        // 0=Sun..6=Sat, empty = every day
        std::string Date;             // YYYY-MM-DD for one-off flights
        std::string Callsign, Registration, Hex;
        std::wstring Aircraft, Op, Remark;
        std::wstring Route; // shown under the city, e.g. "Toronto → North Bay"
        std::string Status; // manual override: CANCELLED, DELAYED, ON TIME
        int EstDepMin = -1, EstArrMin = -1;
        std::string Inbound; // flight id this departure waits for
    };

    struct Schedule
    {
        std::wstring Notice;
        std::vector<ScheduledFlight> Flights;
    };

    bool ParseSchedule(const std::string& text, Schedule& s, std::wstring& err);
    bool LoadSchedule(const std::wstring& path, Schedule& s, std::wstring& err);
}
