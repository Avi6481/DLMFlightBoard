#pragma once

// Problems with the files next to the exe. The first one that isn't empty is shown on the map.
namespace Features::Warnings
{
    extern std::wstring Schedule;
    extern std::wstring Settings;
    extern std::wstring Style;
    extern std::wstring Map;

    const std::wstring& Current();
}
