#include "Common.hpp"

#include <cstdarg>

std::wstring Widen(const std::string& s)
{
    if (s.empty())
        return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

std::string Narrow(const std::wstring& w)
{
    if (w.empty())
        return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

std::string ToLowerAscii(std::string s)
{
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z')
            c = (char)(c - 'A' + 'a');
    return s;
}

std::string ToUpperAscii(std::string s)
{
    for (auto& c : s)
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
    return s;
}

std::string Trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (unsigned char)s[a] <= ' ')
        ++a;
    while (b > a && (unsigned char)s[b - 1] <= ' ')
        --b;
    return s.substr(a, b - a);
}

std::wstring ExeDir()
{
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
    std::wstring p(buf, n);
    size_t slash = p.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L".\\" : p.substr(0, slash + 1);
}

void Log(const wchar_t* fmt, ...)
{
    static std::mutex s_M;
    wchar_t msg[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(msg, _TRUNCATE, fmt, ap);
    va_end(ap);

    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[2200];
    swprintf_s(line, L"%04d-%02d-%02d %02d:%02d:%02d  %s\n", st.wYear, st.wMonth, st.wDay, st.wHour,
               st.wMinute, st.wSecond, msg);
    OutputDebugStringW(line);

    std::lock_guard<std::mutex> lock(s_M);
    std::wstring dir = ExeDir() + L"logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring path = dir + L"\\dlmboard.log";
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa) && fa.nFileSizeLow > 2 * 1024 * 1024)
    {
        std::wstring old = dir + L"\\dlmboard.old.log";
        MoveFileExW(path.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"a, ccs=UTF-8") == 0 && f)
    {
        fputws(line, f);
        fclose(f);
    }
}

// ------------------------------------------------------------------ clock

static std::mutex s_ClockMutex;
static bool s_Fixed = false;
static double s_FixedValue = 0;
static double s_Offset = 0;

double AppClock::RealNow()
{
    using namespace std::chrono;
    return duration<double>(system_clock::now().time_since_epoch()).count();
}

double AppClock::Now()
{
    std::lock_guard<std::mutex> lock(s_ClockMutex);
    return s_Fixed ? s_FixedValue : RealNow() + s_Offset;
}

void AppClock::SetOffset(double seconds)
{
    std::lock_guard<std::mutex> lock(s_ClockMutex);
    s_Offset = seconds;
}

void AppClock::SetFixed(double epoch)
{
    std::lock_guard<std::mutex> lock(s_ClockMutex);
    s_Fixed = true;
    s_FixedValue = epoch;
}

void AppClock::ClearFixed()
{
    std::lock_guard<std::mutex> lock(s_ClockMutex);
    s_Fixed = false;
}

bool AppClock::IsFixed()
{
    std::lock_guard<std::mutex> lock(s_ClockMutex);
    return s_Fixed;
}

// ------------------------------------------------------------------ local time

LocalDate LocalDateOf(double epoch)
{
    time_t t = (time_t)std::floor(epoch);
    tm lt{};
    localtime_s(&lt, &t);
    LocalDate d;
    d.Year = lt.tm_year + 1900;
    d.Month = lt.tm_mon + 1;
    d.Day = lt.tm_mday;
    d.Wday = lt.tm_wday;
    return d;
}

double LocalEpoch(const LocalDate& date, int minutes)
{
    tm lt{};
    lt.tm_year = date.Year - 1900;
    lt.tm_mon = date.Month - 1;
    lt.tm_mday = date.Day;
    lt.tm_hour = 0;
    lt.tm_min = minutes; // mktime normalises overflow into following days
    lt.tm_sec = 0;
    lt.tm_isdst = -1;
    return (double)mktime(&lt);
}

std::wstring FormatHHMM(double epoch)
{
    time_t t = (time_t)std::floor(epoch + 0.5);
    tm lt{};
    localtime_s(&lt, &t);
    wchar_t buf[16];
    swprintf_s(buf, L"%02d:%02d", lt.tm_hour, lt.tm_min);
    return buf;
}

std::wstring FormatDateLine(double epoch)
{
    time_t t = (time_t)std::floor(epoch);
    tm lt{};
    localtime_s(&lt, &t);
    wchar_t buf[64];
    swprintf_s(buf, L"%s %d %s", Lang::Day(lt.tm_wday), lt.tm_mday, Lang::Month(lt.tm_mon));
    return buf;
}

bool ReadFileUtf8(const std::wstring& path, std::string& out)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size{};
    GetFileSizeEx(h, &size);
    out.resize((size_t)size.QuadPart);
    DWORD read = 0;
    BOOL ok = out.empty() ? TRUE : ReadFile(h, out.data(), (DWORD)out.size(), &read, nullptr);
    CloseHandle(h);
    if (!ok)
        return false;
    out.resize(read);
    return true;
}

bool FileWriteTime(const std::wstring& path, FILETIME& time)
{
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data))
        return false;
    time = data.ftLastWriteTime;
    return true;
}
