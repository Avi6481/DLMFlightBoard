#pragma once

// Config\schedule.json: handed to the tracker at start-up and again whenever the file is saved.
namespace Features::Flights::ScheduleFile
{
    void Load(const std::wstring& configDir);
    void Tick(double now);
}
