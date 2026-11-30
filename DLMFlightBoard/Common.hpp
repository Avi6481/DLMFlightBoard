#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wrl/client.h>

#include <d2d1_1.h>
#include <d2d1_2.h>
#include <d3d11_1.h>
#include <dwrite_1.h>
#include <dxgi1_2.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

#include "Utils/Geo.h"
#include "Utils/Lang.h"

std::wstring Widen(const std::string& s);
std::string Narrow(const std::wstring& s);
std::string ToUpperAscii(std::string s);
std::string ToLowerAscii(std::string s);
std::string Trim(const std::string& s);

// Folder that holds the running .exe (with trailing backslash).
std::wstring ExeDir();
bool ReadFileUtf8(const std::wstring& path, std::string& out);
bool FileWriteTime(const std::wstring& path, FILETIME& time); // false when the file isn't there

// Appends a line to logs\dlmboard.log next to the exe (and to the debugger output).
void Log(const wchar_t* fmt, ...);

// Application clock in UTC epoch seconds. Normally real time; the screenshot/demo
// tooling can pin it to a fixed instant.
namespace AppClock
{
    double Now();
    double RealNow();
    void SetFixed(double epoch);    // pin the clock (used by --screenshot)
    void SetOffset(double seconds); // run the clock shifted (the demo replays a recorded day)
    void ClearFixed();
    bool IsFixed();
}

// Local-time helpers.
struct LocalDate
{
    int Year = 0, Month = 0, Day = 0, Wday = 0; // wday: 0 = Sunday
    int Key() const
    {
        return Year * 10000 + Month * 100 + Day;
    }
};
LocalDate LocalDateOf(double epoch);
// Epoch for local wall-clock time `minutes` after midnight on `date` (minutes may exceed 1440).
double LocalEpoch(const LocalDate& date, int minutes);
std::wstring FormatHHMM(double epoch);
std::wstring FormatDateLine(double epoch); // e.g. "FRIDAY 13 NOVEMBER"
