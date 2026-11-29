// DLM Flight Board - waiting-room flight display for Detour Lake Mine (CDT9).
// Direct3D 11 swap chain + Direct2D/DirectWrite rendering, live ADS-B tracking.

#include "Core/Common/Common.h"

#include <shellapi.h>

#include <map>
#include <set>

#include "Core/Flights/AeroApi.h"
#include "Core/Config/Config.h"
#include "Core/Flights/Demo.h"
#include "Core/Extras/Extras.h"
#include "Core/Network/Http.h"
#include "Core/Map/MapData.h"
#include "App/Renderer.h"
#include "Core/News/News.h"
#include "Core/Roads/Roads.h"
#include "View/Board/Scene.h"
#include "UI/Style/Style.h"
#include "Core/Flights/Tracker.h"
#include "Core/Common/Lang.h"
#include "Core/Flights/Traffic.h"
#include "Core/Weather/Weather.h"

struct Options
{
    bool Demo = false;
    bool Windowed = false;
    int Monitor = -1;
    std::wstring ConfigDir;
    std::wstring Screenshot;
    std::wstring AeroFile; // load a saved AeroAPI response instead of calling the API
    UINT ShotW = 1920, ShotH = 1080;
    bool SizeSet = false; // --size given (also sizes a --windowed window)
    double AtMinutes = 0;
    int DemoAt = -1;        // --demo-at HH:MM: where the replay starts
    std::wstring RoadsFile; // --roads-file DIR: saved 511 data (testing layouts)
    bool Software = false;  // --software: no GPU (what a VM without graphics does anyway)
};

struct AppState
{
    Options Opt;
    Core::Config::Settings Settings;
    Core::Config::Schedule Schedule;
    Core::Map::MapData Map;
    Core::Flights::TrafficStore Store;
    Core::Flights::FeedPoller Poller;
    Core::Weather::WeatherService Weather;
    Core::Flights::AeroApiPoller Aero;
    uint64_t AeroVersion = 0;
    Core::Extras::AlertService Alerts;
    Core::Extras::RouteService Routes;
    std::vector<Core::Extras::WeatherAlert> AlertList;
    std::set<std::string> AlertIds;
    bool AlertsPrimed = false;
    double NextAlerts = 0;
    Core::Extras::AuroraService Aurora;
    Core::Roads::RoadService Roads;
    Core::Roads::RoadSnapshot RoadData;
    Core::News::NewsService News;
    Core::News::NewsSnapshot NewsData;
    double NextRoads = 0;
    std::vector<Core::Extras::KpBin> KpBins;
    double NextKp = 0;
    double Started = 0;
    Core::Flights::Tracker Tracker;
    Core::Flights::DemoWorld Demo;
    App::Renderer Renderer;
    View::Board::Scene Scene;
    UI::Style::Style Style;

    std::wstring ConfigDir, SchedulePath, StylePath;
    FILETIME ScheduleTime{}, StyleTime{};
    double NextStyleCheck = 0;
    std::wstring SettingsWarning, ScheduleWarning, MapWarning, StyleWarning;

    std::vector<Core::Flights::Aircraft> Traffic;
    std::vector<Core::Weather::Metar> Wx;
    Core::Flights::ViewModel Vm, VmFr; // the same board in English and French
    double NextSnapshot = 0, NextTrack = 0, NextDemo = 0, NextSchedCheck = 0, NextWx = 0, NextPrune = 0, NextBuild = 0;
    double FeedStaleSec = 60;

    HWND Hwnd = nullptr;
    bool Fullscreen = true;
    bool ResizePending = false;
    bool Running = true;
};

static AppState* s_App = nullptr;

static Options ParseArgs()
{
    Options o;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i)
    {
        std::wstring a = argv[i];
        auto next = [&]() -> std::wstring
        { return i + 1 < argc ? argv[++i] : L""; };
        if (a == L"--demo")
            o.Demo = true;
        else if (a == L"--windowed")
            o.Windowed = true;
        else if (a == L"--software")
            o.Software = true;
        else if (a == L"--monitor")
            o.Monitor = _wtoi(next().c_str());
        else if (a == L"--config")
            o.ConfigDir = next();
        else if (a == L"--screenshot")
            o.Screenshot = next();
        else if (a == L"--size")
            o.SizeSet = swscanf_s(next().c_str(), L"%ux%u", &o.ShotW, &o.ShotH) == 2;
        else if (a == L"--at")
            o.AtMinutes = _wtof(next().c_str());
        else if (a == L"--roads-file")
            o.RoadsFile = next();
        else if (a == L"--demo-at")
        {
            int h = 0, m = 0;
            if (swscanf_s(next().c_str(), L"%d:%d", &h, &m) == 2)
                o.DemoAt = h * 60 + m;
        }
        else if (a == L"--aeroapi-file")
            o.AeroFile = next();
    }
    LocalFree(argv);
    return o;
}

// ---------------------------------------------------------------- delay log (logs\flights.csv)
// One row per finished flight. Read back at start-up so a restart doesn't forget what landed.

static std::wstring FlightLogPath()
{
    return ExeDir() + L"logs\\flights.csv";
}

static std::string CsvField(const std::string& s)
{
    if (s.find_first_of(",\"\n") == std::string::npos)
        return s;
    std::string out = "\"";
    for (char c : s)
        out += (c == '"') ? std::string("\"\"") : std::string(1, c);
    return out + "\"";
}

static std::vector<std::string> CsvSplit(const std::string& line)
{
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i)
    {
        char c = line[i];
        if (quoted)
        {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"')
            {
                cur += '"';
                ++i;
            }
            else if (c == '"')
                quoted = false;
            else
                cur += c;
        }
        else if (c == '"')
            quoted = true;
        else if (c == ',')
        {
            out.push_back(cur);
            cur.clear();
        }
        else if (c != '\r')
            cur += c;
    }
    out.push_back(cur);
    return out;
}

static void AppendFlightLog(const Core::Flights::FlightState& s)
{
    if (s.ArrivalTimeUnknown)
        return; // nothing reliable to record
    std::wstring dir = ExeDir() + L"logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring path = FlightLogPath();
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
    bool cancelled = s.Phase == Core::Flights::Phase::Cancelled;
    std::string delay = cancelled ? "" : std::to_string((long long)std::llround((s.ActualArr - s.SchedArr) / 60.0));
    std::string source = cancelled ? "schedule" : (s.ArrivalEstimated ? "estimated" : "ads-b");
    std::string row = std::string(date) + "," + CsvField(s.Def.Flight) + "," + s.Def.From + "," + s.Def.To + "," +
                      CsvField(Narrow(s.Def.Aircraft)) + "," + CsvField(s.Def.Registration) + "," + hm(s.SchedDep) +
                      "," + (cancelled ? "" : hm(s.ActualDep)) + "," + hm(s.SchedArr) + "," +
                      (cancelled ? "" : hm(s.ActualArr)) + "," + delay + "," + (cancelled ? "CANCELLED" : "LANDED") +
                      "," + source + "\n";
    fputs(row.c_str(), f);
    fclose(f);
}

static std::map<std::string, Core::Flights::RestoredFlight> ReadFlightLog(double now)
{
    std::map<std::string, Core::Flights::RestoredFlight> out;
    std::string text;
    if (!ReadFileUtf8(FlightLogPath(), text))
        return out;
    LocalDate today = LocalDateOf(now), yesterday = LocalDateOf(now - 86400);
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        auto c = CsvSplit(line);
        if (c.size() < 12)
            continue;
        LocalDate d;
        if (sscanf_s(c[0].c_str(), "%d-%d-%d", &d.Year, &d.Month, &d.Day) != 3)
            continue;
        if (d.Key() != today.Key() && d.Key() != yesterday.Key())
            continue;
        Core::Flights::RestoredFlight r;
        r.Cancelled = c[11] == "CANCELLED";
        r.Estimated = c.size() > 12 && c[12] == "estimated";
        int dep = Core::Config::ParseClock(c[7]), arr = Core::Config::ParseClock(c[9]);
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

// ---------------------------------------------------------------- today's paths (logs\tracks-<date>.csv)
// Every point the tracker keeps for today's map layer, so a restart doesn't wipe the day's lines.

static std::wstring TrackLogPath(const LocalDate& d)
{
    wchar_t name[48];
    swprintf_s(name, L"logs\\tracks-%04d-%02d-%02d.csv", d.Year, d.Month, d.Day);
    return ExeDir() + name;
}

static void AppendTrackPoint(const std::string& key, const Core::Flights::TrackLog& log, Geo::LL p)
{
    std::wstring dir = ExeDir() + L"logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    FILE* f = nullptr;
    if (_wfopen_s(&f, TrackLogPath(LocalDateOf(AppClock::Now())).c_str(), L"ab") != 0 || !f)
        return;
    char row[256];
    sprintf_s(row, ",%s,%s,%.5f,%.5f\n", log.From.c_str(), log.To.c_str(), p.Lat, p.Lon);
    fputs((CsvField(key) + row).c_str(), f);
    fclose(f);
}

static std::map<std::string, Core::Flights::TrackLog> ReadTrackLog(const LocalDate& day)
{
    std::map<std::string, Core::Flights::TrackLog> out;
    std::string text;
    if (!ReadFileUtf8(TrackLogPath(day), text))
        return out;
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        auto c = CsvSplit(line);
        if (c.size() < 5)
            continue;
        Core::Flights::TrackLog& t = out[c[0]];
        t.From = c[1];
        t.To = c[2];
        t.Pts.push_back({atof(c[3].c_str()), atof(c[4].c_str())});
    }
    return out;
}

// Only today's file is ever read; older ones are removed after a month.
static void PruneTrackLogs(double now)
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

static bool FileTime(const std::wstring& path, FILETIME& ft)
{
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa))
        return false;
    ft = fa.ftLastWriteTime;
    return true;
}

static void ReloadScheduleIfChanged(AppState& app, bool force)
{
    FILETIME ft{};
    if (!FileTime(app.SchedulePath, ft))
    {
        app.ScheduleWarning = L"schedule.json not found in " + app.ConfigDir;
        return;
    }
    if (!force && CompareFileTime(&ft, &app.ScheduleTime) == 0)
        return;
    app.ScheduleTime = ft;
    Core::Config::Schedule s;
    std::wstring err;
    if (Core::Config::LoadSchedule(app.SchedulePath, s, err))
    {
        app.Schedule = s;
        app.Tracker.SetSchedule(app.Schedule);
        app.ScheduleWarning.clear();
        Log(L"schedule loaded: %zu flights", s.Flights.size());
    }
    else
    {
        app.ScheduleWarning = err + L" (still showing the last good schedule)";
        Log(L"schedule error: %s", err.c_str());
    }
}

// Config\style.json is the live tuning file: save it and the TV restyles within a second.
static void ReloadStyleIfChanged(AppState& app, bool force)
{
    FILETIME ft{};
    if (!FileTime(app.StylePath, ft))
        return;
    if (!force && CompareFileTime(&ft, &app.StyleTime) == 0)
        return;
    app.StyleTime = ft;
    UI::Style::Style st;
    std::wstring err;
    if (UI::Style::LoadStyle(app.StylePath, st, err))
    {
        app.Style = st;
        app.Scene.SetStyle(st);
        app.StyleWarning.clear();
        Log(L"style loaded");
    }
    else
    {
        app.StyleWarning = err + L" (keeping the previous style)";
    }
}

static bool FeedHealthy(const AppState& app, double now)
{
    Core::Flights::FeedHealth h = app.Store.Health();
    if (h.Demo)
        return true;
    return h.LastOk > 0 && now - h.LastOk < app.FeedStaleSec;
}

static void TrackerStep(AppState& app, double now, const std::vector<Core::Flights::Aircraft>& traffic)
{
    app.Tracker.Update(now, traffic, FeedHealthy(app, now));
    for (const auto& e : app.Tracker.TakeEvents())
        app.Scene.PushToast(e.Text, e.TextFr, e.Tone, e.Kind, now);
}

// The board in both languages; the scene shows one and cross-fades when it switches.
static void BuildViews(AppState& app, double now)
{
    {
        Lang::Scope en(Lang::Language::En);
        app.Tracker.Build(now, app.Traffic, app.Vm);
    }
    {
        Lang::Scope fr(Lang::Language::Fr);
        app.Tracker.Build(now, app.Traffic, app.VmFr);
    }
    for (auto* vm : {&app.Vm, &app.VmFr})
        for (auto& o : vm->Overhead)
            app.Routes.Lookup(o.Callsign, o.Airline, o.Route);
}

static void Tick(AppState& app, double now)
{
    std::vector<Core::Flights::ProviderFlight> flights;
    if (app.Aero.Take(app.AeroVersion, flights))
        app.Tracker.SetProviderFlights(std::move(flights));
    if (now >= app.NextStyleCheck)
    {
        ReloadStyleIfChanged(app, false);
        app.NextStyleCheck = now + 1;
    }
    if (app.Opt.Demo && now >= app.NextDemo)
    {
        app.Store.Ingest(app.Demo.Sample(now), L"DEMO", now);
        app.NextDemo = now + 2.0;
    }
    if (now >= app.NextPrune)
    {
        app.Store.Prune(now);
        app.NextPrune = now + 30;
    }
    if (now >= app.NextSnapshot)
    {
        app.Traffic = app.Store.Snapshot();
        app.NextSnapshot = now + 0.5;
    }
    if (now >= app.NextWx)
    {
        app.Wx = app.Weather.Snapshot();
        app.NextWx = now + 5;
    }
    if (now >= app.NextSchedCheck)
    {
        ReloadScheduleIfChanged(app, false);
        app.NextSchedCheck = now + 3;
    }
    if (now >= app.NextTrack)
    {
        TrackerStep(app, now, app.Traffic);
        app.NextTrack = now + 1.0;
    }
    if (now >= app.NextRoads)
    {
        app.RoadData = app.Roads.Snapshot();
        app.NewsData = app.News.Snapshot();
        app.NextRoads = now + 5;
    }
    if (now >= app.NextKp)
    {
        app.KpBins = app.Aurora.Snapshot();
        app.NextKp = now + 60;
    }
    if (now >= app.NextAlerts)
    {
        app.AlertList = app.Alerts.Snapshot();
        // A new alert covering the mine or a destination gets a notification (not the ones
        // already active when the app starts).
        for (const auto& w : app.AlertList)
        {
            if (w.Airports.empty() || app.AlertIds.count(w.Id))
                continue;
            app.AlertIds.insert(w.Id);
            if (app.AlertsPrimed)
                app.Scene.PushToast(L"New " + Lang::Lower(w.Name) + L"  ·  " + w.Area, w.NameFr + L"  ·  " + w.AreaFr,
                                    w.Severity() >= 3 ? Core::Flights::Tone::Bad : Core::Flights::Tone::Warn, Core::Flights::EventKind::Weather, now);
        }
        if (!app.AlertList.empty() || now > app.Started + 90)
            app.AlertsPrimed = true;
        app.NextAlerts = now + 5;
    }
    // Both language boards, 4x a second: nothing on them changes faster (planes move well under
    // a pixel in that time) and the scene animates between updates.
    if (now >= app.NextBuild || now < app.NextBuild - 1.0)
    {
        BuildViews(app, now);
        app.NextBuild = now + 0.25;
    }
}

static HRESULT RenderFrame(AppState& app, double now)
{
    View::Board::FrameInput in;
    in.Now = now;
    in.Vm = &app.Vm;
    in.VmFr = &app.VmFr;
    in.Traffic = &app.Traffic;
    in.Weather = &app.Wx;
    in.Alerts = &app.AlertList;
    in.Health = app.Store.Health();
    in.FeedConfigured = !app.Settings.Feeds.empty();
    in.FeedStaleSec = app.FeedStaleSec;
    Core::Flights::AeroApiHealth ah = app.Aero.Health();
    in.AeroEnabled = ah.Enabled;
    in.AeroLastOk = ah.LastOk;
    in.AeroError = ah.Error;
    if (app.Settings.Aurora)
        if (const Core::Config::Airport* home = app.Settings.Home())
            in.Aurora = Core::Extras::AuroraFor(app.KpBins, now, home->Ll(), app.Settings.AuroraMinKp);
    in.Roads = &app.RoadData;
    in.News = &app.NewsData;
    in.Warning = !app.ScheduleWarning.empty()   ? app.ScheduleWarning
                 : !app.SettingsWarning.empty() ? app.SettingsWarning
                 : !app.StyleWarning.empty()    ? app.StyleWarning
                                                : app.MapWarning;
    return app.Scene.Render(in);
}

// Fast-forward the simulated world so the demo opens mid-day with history. The last couple of
// minutes run with notifications on, so whatever just happened shows up as a toast.
static void PrerollDemo(AppState& app, double now)
{
    double quietUntil = now - 120;
    double from = std::min(now - 175 * 60.0, app.Demo.FirstTakeoff() - 600);
    for (double t = from; t < now; t += 10)
    {
        app.Store.Ingest(app.Demo.Sample(t), L"DEMO", t);
        if (t < quietUntil)
        {
            app.Tracker.Update(t, app.Store.Snapshot(), true);
            app.Tracker.TakeEvents();
        }
        else
        {
            TrackerStep(app, t, app.Store.Snapshot());
        }
    }
    app.NextDemo = 0;
}

// ---------------------------------------------------------------- window

static RECT MonitorRect(int index)
{
    struct Ctx
    {
        std::vector<RECT> Rects;
    } ctx;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL
        {
            MONITORINFO mi{sizeof(mi)};
            GetMonitorInfoW(m, &mi);
            auto* c = reinterpret_cast<Ctx*>(p);
            if (mi.dwFlags & MONITORINFOF_PRIMARY)
                c->Rects.insert(c->Rects.begin(), mi.rcMonitor);
            else
                c->Rects.push_back(mi.rcMonitor);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    if (ctx.Rects.empty())
        return {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (index < 0 || index >= (int)ctx.Rects.size())
        index = 0;
    return ctx.Rects[index];
}

// Puts a window in front of everything once, even when it was started from a background
// process (Windows won't hand focus to those; a topmost toggle still lifts it to the top).
static void BringToFront(HWND hwnd)
{
    if (IsIconic(hwnd))
        ShowWindow(hwnd, SW_RESTORE);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd);
}

static void ApplyWindowMode(AppState& app)
{
    int monitor = app.Opt.Monitor >= 0 ? app.Opt.Monitor : app.Settings.Monitor;
    RECT mr = MonitorRect(monitor);
    if (app.Fullscreen)
    {
        SetWindowLongPtrW(app.Hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(app.Hwnd, HWND_TOP, mr.left, mr.top, mr.right - mr.left, mr.bottom - mr.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    else
    {
        SetWindowLongPtrW(app.Hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        int w = std::min<int>(1600, (mr.right - mr.left) * 9 / 10);
        int h = w * 9 / 16;
        if (app.Opt.SizeSet)
        { // --windowed --size 1920x1080: an exact canvas (testing a VM / VNC size)
            w = (int)app.Opt.ShotW;
            h = (int)app.Opt.ShotH;
        }
        RECT rc{0, 0, w, h};
        AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
        int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
        SetWindowPos(app.Hwnd, HWND_NOTOPMOST, mr.left + ((mr.right - mr.left) - ww) / 2,
                     mr.top + ((mr.bottom - mr.top) - wh) / 2, ww, wh, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    AppState* app = s_App;
    switch (msg)
    {
        case WM_SIZE:
            if (app)
                app->ResizePending = true;
            return 0;
        case WM_KEYDOWN:
            if (!app)
                break;
            if (wp == VK_ESCAPE)
            {
                DestroyWindow(hwnd);
                return 0;
            }
            if (wp == VK_F11)
            {
                app->Fullscreen = !app->Fullscreen;
                ApplyWindowMode(*app);
                return 0;
            }
            break;
        case WM_SETCURSOR:
            if (app && app->Fullscreen && app->Settings.HideCursor && LOWORD(lp) == HTCLIENT)
            {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_DISPLAYCHANGE:
            if (app && app->Fullscreen)
                ApplyWindowMode(*app);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_DESTROY:
            if (app)
                app->Running = false;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static int RunScreenshot(AppState& app)
{
    if (!app.Renderer.CreateOffscreen(app.Opt.ShotW, app.Opt.ShotH))
        return 3;
    if (!app.Scene.Init(&app.Renderer, &app.Settings, &app.Map))
        return 4;
    double now = AppClock::Now();
    if (!app.Opt.Demo)
    {
        for (const auto& f : app.Settings.Feeds)
        {
            Core::Network::HttpResult r = Core::Network::HttpGet(f.Url, f.Headers);
            std::vector<Core::Flights::Aircraft> list;
            std::string perr;
            if (r.Ok && Core::Flights::ParseAdsbJson(r.Body, now, list, &perr))
                app.Store.Ingest(std::move(list), f.Name, now);
            else
                app.Store.ReportError(f.Name, r.Ok ? Widen(perr) : r.Error);
        }
    }
    if (app.Settings.WeatherEnabled)
        app.Weather.FetchOnce(app.Settings);
    if (app.Settings.WeatherAlerts)
        app.Alerts.FetchOnce(app.Settings);
    if (app.Settings.Aurora)
        app.Aurora.FetchOnce();
    std::vector<Core::Flights::ProviderFlight> flights;
    if (app.Aero.Take(app.AeroVersion, flights))
        app.Tracker.SetProviderFlights(std::move(flights));
    app.Traffic = app.Store.Snapshot();
    app.Wx = app.Weather.Snapshot();
    app.AlertList = app.Alerts.Snapshot();
    app.KpBins = app.Aurora.Snapshot();
    if (app.Settings.RoadsEnabled)
        app.Roads.FetchOnce(app.Settings, true); // live roads even in the demo
    app.RoadData = app.Roads.Snapshot();
    app.News.FetchOnce(app.Settings);
    app.NewsData = app.News.Snapshot();
    TrackerStep(app, now, app.Traffic);
    BuildViews(app, now);
    if (app.Settings.OverheadRoutes && app.Settings.ShowOtherTraffic)
    {
        for (auto& o : app.Vm.Overhead)
            app.Routes.ResolveNow(o.Callsign);
        BuildViews(app, now); // again, now that the airline names are in
    }
    // Render the last few seconds frame by frame so entrances, typing and glides play out
    // exactly as they would on the TV.
    HRESULT hr = S_OK;
    for (int i = 0; i <= 50 && SUCCEEDED(hr); ++i)
        hr = RenderFrame(app, now - 5.0 + i * 0.1);
    if (FAILED(hr))
        return 5;
    if (!app.Renderer.SavePng(app.Opt.Screenshot))
        return 6;
    Log(L"screenshot written: %s", app.Opt.Screenshot.c_str());
    return 0;
}

static int Run(HINSTANCE inst);

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int rc = Run(inst); // every COM object is released before COM shuts down
    s_App = nullptr;
    CoUninitialize();
    return rc;
}

static int Run(HINSTANCE inst)
{
    AppState app;
    s_App = &app;
    app.Opt = ParseArgs();
    bool shot = !app.Opt.Screenshot.empty();

    HANDLE single = nullptr;
    if (!shot)
    {
        single = CreateMutexW(nullptr, TRUE, L"Local\\DLMFlightBoard.SingleInstance");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            // Already running (maybe behind other windows): show that one instead of a second copy.
            if (HWND other = FindWindowW(L"DLMFlightBoard", nullptr))
                BringToFront(other);
            return 0;
        }
    }

    if (app.Opt.Demo)
    {
        // The demo replays a recorded day: the clock runs on that day's timeline.
        int start = app.Opt.DemoAt >= 0 ? app.Opt.DemoAt : Core::Flights::DemoWorld::DefaultStartMinutes();
        AppClock::SetOffset(LocalEpoch(Core::Flights::DemoWorld::ReplayDay(), start) - AppClock::RealNow());
    }
    if (app.Opt.AtMinutes != 0)
        AppClock::SetFixed(AppClock::RealNow() + app.Opt.AtMinutes * 60);
    if (shot)
        AppClock::SetFixed(AppClock::Now());

    app.ConfigDir = app.Opt.ConfigDir.empty() ? ExeDir() + L"Config" : app.Opt.ConfigDir;
    if (app.ConfigDir.back() == L'\\' || app.ConfigDir.back() == L'/')
        app.ConfigDir.pop_back();
    std::wstring err;
    if (!Core::Config::LoadSettings(app.ConfigDir + L"\\settings.json", app.Settings, err))
    {
        app.SettingsWarning = err;
        Log(L"%s", err.c_str());
    }
    if (!app.Map.Load(ExeDir() + L"Assets\\Map\\region.dlmmap", err))
    {
        app.MapWarning = err;
        Log(L"%s", err.c_str());
    }
    double minInterval = 1e9;
    for (const auto& f : app.Settings.Feeds)
        minInterval = std::min(minInterval, f.IntervalSec);
    app.FeedStaleSec = std::max(60.0, (minInterval < 1e8 ? minInterval : 10) * 4);
    app.Fullscreen = app.Settings.Fullscreen && !app.Opt.Windowed;
    if (!app.Opt.RoadsFile.empty())
        app.Settings.RoadsTestDir = app.Opt.RoadsFile;
    app.Tracker.Configure(&app.Settings);
    app.StylePath = app.ConfigDir + L"\\style.json";
    ReloadStyleIfChanged(app, true);

    if (!app.Opt.AeroFile.empty())
    {
        if (!app.Aero.LoadFile(app.Opt.AeroFile, err))
            Log(L"aeroapi file: %s", err.c_str());
    }
    else if (app.Settings.Aeroapi.Enabled && !shot && !app.Opt.Demo)
    {
        app.Aero.Start(app.Settings); // screenshots never spend API credit
    }

    double now = AppClock::Now();
    app.Started = now;
    if (app.Settings.OverheadRoutes && app.Settings.ShowOtherTraffic && !shot)
        app.Routes.Start(); // screenshots resolve inline
    if (!shot)
        app.Roads.Start(app.Settings); // real road data in the demo too: it isn't flight data
    if (!shot)
        app.News.Start(app.Settings);
    if (app.Opt.Demo)
    {
        app.Demo.Build(app.Settings);
        app.Store.SetDemo(true);
    }
    else if (!shot)
    {
        app.Tracker.Restore(ReadFlightLog(now));
        app.Tracker.OnCompleted(AppendFlightLog);
        PruneTrackLogs(now);
        app.Tracker.RestoreTracks(LocalDateOf(now).Key(), ReadTrackLog(LocalDateOf(now)));
        app.Tracker.OnTrackPoint(AppendTrackPoint);
    }
    // The real schedule in both modes; in the demo it's the recorded day's own rotation.
    app.SchedulePath = app.ConfigDir + L"\\schedule.json";
    ReloadScheduleIfChanged(app, true);
    if (!app.Opt.Demo && app.Settings.Feeds.empty())
        Log(L"no ADS-B feeds configured in settings.json");
    if (!shot)
    {
        if (!app.Opt.Demo)
            app.Poller.Start(app.Settings.Feeds, &app.Store);
        // Weather, alerts and the northern lights are always live; only aircraft are simulated.
        app.Weather.Start(app.Settings);
        if (app.Settings.WeatherAlerts)
            app.Alerts.Start(app.Settings);
        if (app.Settings.Aurora)
            app.Aurora.Start();
    }
    if (app.Opt.Demo)
    {
        PrerollDemo(app, now);
        app.Store.Ingest(app.Demo.Sample(now), L"DEMO", now);
    }

    app.Renderer.ForceSoftware(app.Opt.Software);
    if (!app.Renderer.Init())
    {
        MessageBoxW(nullptr, L"Could not start Direct3D 11 / Direct2D.", L"DLM Flight Board", MB_ICONERROR);
        return 2;
    }
    if (shot)
        return RunScreenshot(app);

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"DLMFlightBoard";
    RegisterClassExW(&wc);
    app.Hwnd = CreateWindowExW(0, wc.lpszClassName, L"DLM Flight Board", WS_POPUP, 0, 0, 1280, 720, nullptr, nullptr,
                               inst, nullptr);
    if (!app.Hwnd)
        return 3;
    ApplyWindowMode(app);
    BringToFront(app.Hwnd);
    if (!app.Renderer.AttachWindow(app.Hwnd) || !app.Scene.Init(&app.Renderer, &app.Settings, &app.Map))
    {
        MessageBoxW(app.Hwnd, L"Could not create the display surface.", L"DLM Flight Board", MB_ICONERROR);
        return 4;
    }
    if (app.Settings.KeepAwake)
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    Log(L"started (%s, %ux%u)", app.Opt.Demo ? L"demo" : L"live", app.Renderer.Width(), app.Renderer.Height());

    MSG msg{};
    while (app.Running)
    {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                app.Running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!app.Running)
            break;
        if (IsIconic(app.Hwnd))
        {
            Sleep(100);
            continue;
        }
        if (app.ResizePending)
        {
            app.ResizePending = false;
            if (!app.Renderer.Resize())
            {
                app.Scene.ReleaseDeviceResources();
                app.Renderer.RecreateDevice();
            }
        }
        now = AppClock::Now();
        Tick(app, now);
        HRESULT hr = RenderFrame(app, now);
        if (hr == D2DERR_RECREATE_TARGET)
        {
            app.Scene.ReleaseDeviceResources();
            if (!app.Renderer.RecreateDevice())
                Sleep(1000);
            continue;
        }
        hr = app.Renderer.Present((UINT)app.Settings.SyncInterval);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        {
            app.Scene.ReleaseDeviceResources();
            if (!app.Renderer.RecreateDevice())
                Sleep(1000);
        }
        else if (hr == DXGI_STATUS_OCCLUDED)
        {
            Sleep(50);
        }
        else if (app.Scene.Idle())
        {
            Sleep(180); // night screen: the clock only changes once a minute
        }
    }

    SetThreadExecutionState(ES_CONTINUOUS);
    app.Poller.Stop();
    app.Weather.Stop();
    app.Aero.Stop();
    app.Alerts.Stop();
    app.Aurora.Stop();
    app.Roads.Stop();
    app.News.Stop();
    app.Routes.Stop();
    if (single)
        CloseHandle(single);
    return 0;
}
