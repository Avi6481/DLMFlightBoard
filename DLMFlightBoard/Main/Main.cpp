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

namespace {

struct Options {
    bool demo = false;
    bool windowed = false;
    int monitor = -1;
    std::wstring configDir;
    std::wstring screenshot;
    std::wstring aeroFile;  // load a saved AeroAPI response instead of calling the API
    UINT shotW = 1920, shotH = 1080;
    bool sizeSet = false;          // --size given (also sizes a --windowed window)
    double atMinutes = 0;
    int demoAt = -1;               // --demo-at HH:MM: where the replay starts
    std::wstring roadsFile;        // --roads-file DIR: saved 511 data (testing layouts)
    bool software = false;         // --software: no GPU (what a VM without graphics does anyway)
};

struct AppState {
    Options opt;
    Core::Config::Settings settings;
    Core::Config::Schedule schedule;
    Core::Map::MapData map;
    Core::Flights::TrafficStore store;
    Core::Flights::FeedPoller poller;
    Core::Weather::WeatherService weather;
    Core::Flights::AeroApiPoller aero;
    uint64_t aeroVersion = 0;
    Core::Extras::AlertService alerts;
    Core::Extras::RouteService routes;
    std::vector<Core::Extras::WeatherAlert> alertList;
    std::set<std::string> alertIds;
    bool alertsPrimed = false;
    double nextAlerts = 0;
    Core::Extras::AuroraService aurora;
    Core::Roads::RoadService roads;
    Core::Roads::RoadSnapshot roadData;
    Core::News::NewsService news;
    Core::News::NewsSnapshot newsData;
    double nextRoads = 0;
    std::vector<Core::Extras::KpBin> kpBins;
    double nextKp = 0;
    double started = 0;
    Core::Flights::Tracker tracker;
    Core::Flights::DemoWorld demo;
    App::Renderer renderer;
    View::Board::Scene scene;
    UI::Style::Style style;

    std::wstring configDir, schedulePath, stylePath;
    FILETIME scheduleTime{}, styleTime{};
    double nextStyleCheck = 0;
    std::wstring settingsWarning, scheduleWarning, mapWarning, styleWarning;

    std::vector<Core::Flights::Aircraft> traffic;
    std::vector<Core::Weather::Metar> wx;
    Core::Flights::ViewModel vm, vmFr;  // the same board in English and French
    double nextSnapshot = 0, nextTrack = 0, nextDemo = 0, nextSchedCheck = 0, nextWx = 0, nextPrune = 0, nextBuild = 0;
    double feedStaleSec = 60;

    HWND hwnd = nullptr;
    bool fullscreen = true;
    bool resizePending = false;
    bool running = true;
};

AppState* g_app = nullptr;

Options ParseArgs() {
    Options o;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        auto next = [&]() -> std::wstring { return i + 1 < argc ? argv[++i] : L""; };
        if (a == L"--demo") o.demo = true;
        else if (a == L"--windowed") o.windowed = true;
        else if (a == L"--software") o.software = true;
        else if (a == L"--monitor") o.monitor = _wtoi(next().c_str());
        else if (a == L"--config") o.configDir = next();
        else if (a == L"--screenshot") o.screenshot = next();
        else if (a == L"--size") o.sizeSet = swscanf_s(next().c_str(), L"%ux%u", &o.shotW, &o.shotH) == 2;
        else if (a == L"--at") o.atMinutes = _wtof(next().c_str());
        else if (a == L"--roads-file") o.roadsFile = next();
        else if (a == L"--demo-at") {
            int h = 0, m = 0;
            if (swscanf_s(next().c_str(), L"%d:%d", &h, &m) == 2) o.demoAt = h * 60 + m;
        }
        else if (a == L"--aeroapi-file") o.aeroFile = next();
    }
    LocalFree(argv);
    return o;
}

// ---------------------------------------------------------------- delay log (logs\flights.csv)
// One row per finished flight. Read back at start-up so a restart doesn't forget what landed.

std::wstring FlightLogPath() { return ExeDir() + L"logs\\flights.csv"; }

std::string CsvField(const std::string& s) {
    if (s.find_first_of(",\"\n") == std::string::npos) return s;
    std::string out = "\"";
    for (char c : s) out += (c == '"') ? std::string("\"\"") : std::string(1, c);
    return out + "\"";
}

std::vector<std::string> CsvSplit(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (quoted) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
            else if (c == '"') quoted = false;
            else cur += c;
        } else if (c == '"') quoted = true;
        else if (c == ',') { out.push_back(cur); cur.clear(); }
        else if (c != '\r') cur += c;
    }
    out.push_back(cur);
    return out;
}

void AppendFlightLog(const Core::Flights::FlightState& s) {
    if (s.arrivalTimeUnknown) return;  // nothing reliable to record
    std::wstring dir = ExeDir() + L"logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    std::wstring path = FlightLogPath();
    bool fresh = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"ab") != 0 || !f) return;
    if (fresh)
        fputs("date,flight,from,to,aircraft,registration,sched_dep,actual_dep,sched_arr,actual_arr,"
              "arrival_delay_min,result,source\n",
              f);
    char date[16];
    sprintf_s(date, "%04d-%02d-%02d", s.date.year, s.date.month, s.date.day);
    auto hm = [](double e) { return e > 0 ? Narrow(FormatHHMM(e)) : std::string(); };
    bool cancelled = s.phase == Core::Flights::Phase::Cancelled;
    std::string delay = cancelled ? "" : std::to_string((long long)std::llround((s.actualArr - s.schedArr) / 60.0));
    std::string source = cancelled ? "schedule" : (s.arrivalEstimated ? "estimated" : "ads-b");
    std::string row = std::string(date) + "," + CsvField(s.def.flight) + "," + s.def.from + "," + s.def.to + "," +
                      CsvField(Narrow(s.def.aircraft)) + "," + CsvField(s.def.registration) + "," + hm(s.schedDep) +
                      "," + (cancelled ? "" : hm(s.actualDep)) + "," + hm(s.schedArr) + "," +
                      (cancelled ? "" : hm(s.actualArr)) + "," + delay + "," + (cancelled ? "CANCELLED" : "LANDED") +
                      "," + source + "\n";
    fputs(row.c_str(), f);
    fclose(f);
}

std::map<std::string, Core::Flights::RestoredFlight> ReadFlightLog(double now) {
    std::map<std::string, Core::Flights::RestoredFlight> out;
    std::string text;
    if (!ReadFileUtf8(FlightLogPath(), text)) return out;
    LocalDate today = LocalDateOf(now), yesterday = LocalDateOf(now - 86400);
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        auto c = CsvSplit(line);
        if (c.size() < 12) continue;
        LocalDate d;
        if (sscanf_s(c[0].c_str(), "%d-%d-%d", &d.year, &d.month, &d.day) != 3) continue;
        if (d.Key() != today.Key() && d.Key() != yesterday.Key()) continue;
        Core::Flights::RestoredFlight r;
        r.cancelled = c[11] == "CANCELLED";
        r.estimated = c.size() > 12 && c[12] == "estimated";
        int dep = Core::Config::ParseClock(c[7]), arr = Core::Config::ParseClock(c[9]);
        if (dep >= 0) r.actualDep = LocalEpoch(d, dep);
        if (arr >= 0) r.actualArr = LocalEpoch(d, arr < dep ? arr + 1440 : arr);
        char key[64];
        sprintf_s(key, "|%04d%02d%02d", d.year, d.month, d.day);
        out[c[1] + key] = r;
    }
    return out;
}

// ---------------------------------------------------------------- today's paths (logs\tracks-<date>.csv)
// Every point the tracker keeps for today's map layer, so a restart doesn't wipe the day's lines.

std::wstring TrackLogPath(const LocalDate& d) {
    wchar_t name[48];
    swprintf_s(name, L"logs\\tracks-%04d-%02d-%02d.csv", d.year, d.month, d.day);
    return ExeDir() + name;
}

void AppendTrackPoint(const std::string& key, const Core::Flights::TrackLog& log, Geo::LL p) {
    std::wstring dir = ExeDir() + L"logs";
    CreateDirectoryW(dir.c_str(), nullptr);
    FILE* f = nullptr;
    if (_wfopen_s(&f, TrackLogPath(LocalDateOf(AppClock::Now())).c_str(), L"ab") != 0 || !f) return;
    char row[256];
    sprintf_s(row, ",%s,%s,%.5f,%.5f\n", log.from.c_str(), log.to.c_str(), p.lat, p.lon);
    fputs((CsvField(key) + row).c_str(), f);
    fclose(f);
}

std::map<std::string, Core::Flights::TrackLog> ReadTrackLog(const LocalDate& day) {
    std::map<std::string, Core::Flights::TrackLog> out;
    std::string text;
    if (!ReadFileUtf8(TrackLogPath(day), text)) return out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() : nl + 1;
        auto c = CsvSplit(line);
        if (c.size() < 5) continue;
        Core::Flights::TrackLog& t = out[c[0]];
        t.from = c[1];
        t.to = c[2];
        t.pts.push_back({atof(c[3].c_str()), atof(c[4].c_str())});
    }
    return out;
}

// Only today's file is ever read; older ones are removed after a month.
void PruneTrackLogs(double now) {
    WIN32_FIND_DATAW fd;
    std::wstring dir = ExeDir() + L"logs\\";
    HANDLE h = FindFirstFileW((dir + L"tracks-*.csv").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    int cutoff = LocalDateOf(now - 30 * 86400.0).Key();
    do {
        LocalDate d;
        if (swscanf_s(fd.cFileName, L"tracks-%d-%d-%d.csv", &d.year, &d.month, &d.day) == 3 && d.Key() < cutoff)
            DeleteFileW((dir + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

bool FileTime(const std::wstring& path, FILETIME& ft) {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return false;
    ft = fa.ftLastWriteTime;
    return true;
}

void ReloadScheduleIfChanged(AppState& app, bool force) {
    FILETIME ft{};
    if (!FileTime(app.schedulePath, ft)) {
        app.scheduleWarning = L"schedule.json not found in " + app.configDir;
        return;
    }
    if (!force && CompareFileTime(&ft, &app.scheduleTime) == 0) return;
    app.scheduleTime = ft;
    Core::Config::Schedule s;
    std::wstring err;
    if (Core::Config::LoadSchedule(app.schedulePath, s, err)) {
        app.schedule = s;
        app.tracker.SetSchedule(app.schedule);
        app.scheduleWarning.clear();
        Log(L"schedule loaded: %zu flights", s.flights.size());
    } else {
        app.scheduleWarning = err + L" (still showing the last good schedule)";
        Log(L"schedule error: %s", err.c_str());
    }
}

// Config\style.json is the live tuning file: save it and the TV restyles within a second.
void ReloadStyleIfChanged(AppState& app, bool force) {
    FILETIME ft{};
    if (!FileTime(app.stylePath, ft)) return;
    if (!force && CompareFileTime(&ft, &app.styleTime) == 0) return;
    app.styleTime = ft;
    UI::Style::Style st;
    std::wstring err;
    if (UI::Style::LoadStyle(app.stylePath, st, err)) {
        app.style = st;
        app.scene.SetStyle(st);
        app.styleWarning.clear();
        Log(L"style loaded");
    } else {
        app.styleWarning = err + L" (keeping the previous style)";
    }
}

bool FeedHealthy(const AppState& app, double now) {
    Core::Flights::FeedHealth h = app.store.Health();
    if (h.demo) return true;
    return h.lastOk > 0 && now - h.lastOk < app.feedStaleSec;
}

void TrackerStep(AppState& app, double now, const std::vector<Core::Flights::Aircraft>& traffic) {
    app.tracker.Update(now, traffic, FeedHealthy(app, now));
    for (const auto& e : app.tracker.TakeEvents()) app.scene.PushToast(e.text, e.textFr, e.tone, e.kind, now);
}

// The board in both languages; the scene shows one and cross-fades when it switches.
void BuildViews(AppState& app, double now) {
    {
        Lang::Scope en(Lang::Language::En);
        app.tracker.Build(now, app.traffic, app.vm);
    }
    {
        Lang::Scope fr(Lang::Language::Fr);
        app.tracker.Build(now, app.traffic, app.vmFr);
    }
    for (auto* vm : {&app.vm, &app.vmFr})
        for (auto& o : vm->overhead) app.routes.Lookup(o.callsign, o.airline, o.route);
}

void Tick(AppState& app, double now) {
    std::vector<Core::Flights::ProviderFlight> flights;
    if (app.aero.Take(app.aeroVersion, flights)) app.tracker.SetProviderFlights(std::move(flights));
    if (now >= app.nextStyleCheck) {
        ReloadStyleIfChanged(app, false);
        app.nextStyleCheck = now + 1;
    }
    if (app.opt.demo && now >= app.nextDemo) {
        app.store.Ingest(app.demo.Sample(now), L"DEMO", now);
        app.nextDemo = now + 2.0;
    }
    if (now >= app.nextPrune) {
        app.store.Prune(now);
        app.nextPrune = now + 30;
    }
    if (now >= app.nextSnapshot) {
        app.traffic = app.store.Snapshot();
        app.nextSnapshot = now + 0.5;
    }
    if (now >= app.nextWx) {
        app.wx = app.weather.Snapshot();
        app.nextWx = now + 5;
    }
    if (now >= app.nextSchedCheck) {
        ReloadScheduleIfChanged(app, false);
        app.nextSchedCheck = now + 3;
    }
    if (now >= app.nextTrack) {
        TrackerStep(app, now, app.traffic);
        app.nextTrack = now + 1.0;
    }
    if (now >= app.nextRoads) {
        app.roadData = app.roads.Snapshot();
        app.newsData = app.news.Snapshot();
        app.nextRoads = now + 5;
    }
    if (now >= app.nextKp) {
        app.kpBins = app.aurora.Snapshot();
        app.nextKp = now + 60;
    }
    if (now >= app.nextAlerts) {
        app.alertList = app.alerts.Snapshot();
        // A new alert covering the mine or a destination gets a notification (not the ones
        // already active when the app starts).
        for (const auto& w : app.alertList) {
            if (w.airports.empty() || app.alertIds.count(w.id)) continue;
            app.alertIds.insert(w.id);
            if (app.alertsPrimed)
                app.scene.PushToast(L"New " + Lang::Lower(w.name) + L"  ·  " + w.area, w.nameFr + L"  ·  " + w.areaFr,
                                    w.Severity() >= 3 ? Core::Flights::Tone::Bad : Core::Flights::Tone::Warn, Core::Flights::EventKind::Weather, now);
        }
        if (!app.alertList.empty() || now > app.started + 90) app.alertsPrimed = true;
        app.nextAlerts = now + 5;
    }
    // Both language boards, 4x a second: nothing on them changes faster (planes move well under
    // a pixel in that time) and the scene animates between updates.
    if (now >= app.nextBuild || now < app.nextBuild - 1.0) {
        BuildViews(app, now);
        app.nextBuild = now + 0.25;
    }
}

HRESULT RenderFrame(AppState& app, double now) {
    View::Board::FrameInput in;
    in.now = now;
    in.vm = &app.vm;
    in.vmFr = &app.vmFr;
    in.traffic = &app.traffic;
    in.weather = &app.wx;
    in.alerts = &app.alertList;
    in.health = app.store.Health();
    in.feedConfigured = !app.settings.feeds.empty();
    in.feedStaleSec = app.feedStaleSec;
    Core::Flights::AeroApiHealth ah = app.aero.Health();
    in.aeroEnabled = ah.enabled;
    in.aeroLastOk = ah.lastOk;
    in.aeroError = ah.error;
    if (app.settings.aurora)
        if (const Core::Config::Airport* home = app.settings.Home())
            in.aurora = Core::Extras::AuroraFor(app.kpBins, now, home->ll(), app.settings.auroraMinKp);
    in.roads = &app.roadData;
    in.news = &app.newsData;
    in.warning = !app.scheduleWarning.empty()   ? app.scheduleWarning
                 : !app.settingsWarning.empty() ? app.settingsWarning
                 : !app.styleWarning.empty()    ? app.styleWarning
                                                : app.mapWarning;
    return app.scene.Render(in);
}

// Fast-forward the simulated world so the demo opens mid-day with history. The last couple of
// minutes run with notifications on, so whatever just happened shows up as a toast.
void PrerollDemo(AppState& app, double now) {
    double quietUntil = now - 120;
    double from = std::min(now - 175 * 60.0, app.demo.FirstTakeoff() - 600);
    for (double t = from; t < now; t += 10) {
        app.store.Ingest(app.demo.Sample(t), L"DEMO", t);
        if (t < quietUntil) {
            app.tracker.Update(t, app.store.Snapshot(), true);
            app.tracker.TakeEvents();
        } else {
            TrackerStep(app, t, app.store.Snapshot());
        }
    }
    app.nextDemo = 0;
}

// ---------------------------------------------------------------- window

RECT MonitorRect(int index) {
    struct Ctx {
        std::vector<RECT> rects;
    } ctx;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL {
            MONITORINFO mi{sizeof(mi)};
            GetMonitorInfoW(m, &mi);
            auto* c = reinterpret_cast<Ctx*>(p);
            if (mi.dwFlags & MONITORINFOF_PRIMARY) c->rects.insert(c->rects.begin(), mi.rcMonitor);
            else c->rects.push_back(mi.rcMonitor);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    if (ctx.rects.empty()) return {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (index < 0 || index >= (int)ctx.rects.size()) index = 0;
    return ctx.rects[index];
}

// Puts a window in front of everything once, even when it was started from a background
// process (Windows won't hand focus to those; a topmost toggle still lifts it to the top).
void BringToFront(HWND hwnd) {
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd);
}

void ApplyWindowMode(AppState& app) {
    int monitor = app.opt.monitor >= 0 ? app.opt.monitor : app.settings.monitor;
    RECT mr = MonitorRect(monitor);
    if (app.fullscreen) {
        SetWindowLongPtrW(app.hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(app.hwnd, HWND_TOP, mr.left, mr.top, mr.right - mr.left, mr.bottom - mr.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        SetWindowLongPtrW(app.hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        int w = std::min<int>(1600, (mr.right - mr.left) * 9 / 10);
        int h = w * 9 / 16;
        if (app.opt.sizeSet) {  // --windowed --size 1920x1080: an exact canvas (testing a VM / VNC size)
            w = (int)app.opt.shotW;
            h = (int)app.opt.shotH;
        }
        RECT rc{0, 0, w, h};
        AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
        int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
        SetWindowPos(app.hwnd, HWND_NOTOPMOST, mr.left + ((mr.right - mr.left) - ww) / 2,
                     mr.top + ((mr.bottom - mr.top) - wh) / 2, ww, wh, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    AppState* app = g_app;
    switch (msg) {
        case WM_SIZE:
            if (app) app->resizePending = true;
            return 0;
        case WM_KEYDOWN:
            if (!app) break;
            if (wp == VK_ESCAPE) {
                DestroyWindow(hwnd);
                return 0;
            }
            if (wp == VK_F11) {
                app->fullscreen = !app->fullscreen;
                ApplyWindowMode(*app);
                return 0;
            }
            break;
        case WM_SETCURSOR:
            if (app && app->fullscreen && app->settings.hideCursor && LOWORD(lp) == HTCLIENT) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_DISPLAYCHANGE:
            if (app && app->fullscreen) ApplyWindowMode(*app);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_DESTROY:
            if (app) app->running = false;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int RunScreenshot(AppState& app) {
    if (!app.renderer.CreateOffscreen(app.opt.shotW, app.opt.shotH)) return 3;
    if (!app.scene.Init(&app.renderer, &app.settings, &app.map)) return 4;
    double now = AppClock::Now();
    if (!app.opt.demo) {
        for (const auto& f : app.settings.feeds) {
            Core::Network::HttpResult r = Core::Network::HttpGet(f.url, f.headers);
            std::vector<Core::Flights::Aircraft> list;
            std::string perr;
            if (r.ok && Core::Flights::ParseAdsbJson(r.body, now, list, &perr)) app.store.Ingest(std::move(list), f.name, now);
            else app.store.ReportError(f.name, r.ok ? Widen(perr) : r.error);
        }
    }
    if (app.settings.weatherEnabled) app.weather.FetchOnce(app.settings);
    if (app.settings.weatherAlerts) app.alerts.FetchOnce(app.settings);
    if (app.settings.aurora) app.aurora.FetchOnce();
    std::vector<Core::Flights::ProviderFlight> flights;
    if (app.aero.Take(app.aeroVersion, flights)) app.tracker.SetProviderFlights(std::move(flights));
    app.traffic = app.store.Snapshot();
    app.wx = app.weather.Snapshot();
    app.alertList = app.alerts.Snapshot();
    app.kpBins = app.aurora.Snapshot();
    if (app.settings.roadsEnabled) app.roads.FetchOnce(app.settings, true);  // live roads even in the demo
    app.roadData = app.roads.Snapshot();
    app.news.FetchOnce(app.settings);
    app.newsData = app.news.Snapshot();
    TrackerStep(app, now, app.traffic);
    BuildViews(app, now);
    if (app.settings.overheadRoutes && app.settings.showOtherTraffic) {
        for (auto& o : app.vm.overhead) app.routes.ResolveNow(o.callsign);
        BuildViews(app, now);  // again, now that the airline names are in
    }
    // Render the last few seconds frame by frame so entrances, typing and glides play out
    // exactly as they would on the TV.
    HRESULT hr = S_OK;
    for (int i = 0; i <= 50 && SUCCEEDED(hr); ++i) hr = RenderFrame(app, now - 5.0 + i * 0.1);
    if (FAILED(hr)) return 5;
    if (!app.renderer.SavePng(app.opt.screenshot)) return 6;
    Log(L"screenshot written: %s", app.opt.screenshot.c_str());
    return 0;
}

}  // namespace

static int Run(HINSTANCE inst);

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int rc = Run(inst);  // every COM object is released before COM shuts down
    g_app = nullptr;
    CoUninitialize();
    return rc;
}

static int Run(HINSTANCE inst) {
    AppState app;
    g_app = &app;
    app.opt = ParseArgs();
    bool shot = !app.opt.screenshot.empty();

    HANDLE single = nullptr;
    if (!shot) {
        single = CreateMutexW(nullptr, TRUE, L"Local\\DLMFlightBoard.SingleInstance");
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            // Already running (maybe behind other windows): show that one instead of a second copy.
            if (HWND other = FindWindowW(L"DLMFlightBoard", nullptr)) BringToFront(other);
            return 0;
        }
    }

    if (app.opt.demo) {
        // The demo replays a recorded day: the clock runs on that day's timeline.
        int start = app.opt.demoAt >= 0 ? app.opt.demoAt : Core::Flights::DemoWorld::DefaultStartMinutes();
        AppClock::SetOffset(LocalEpoch(Core::Flights::DemoWorld::ReplayDay(), start) - AppClock::RealNow());
    }
    if (app.opt.atMinutes != 0) AppClock::SetFixed(AppClock::RealNow() + app.opt.atMinutes * 60);
    if (shot) AppClock::SetFixed(AppClock::Now());

    app.configDir = app.opt.configDir.empty() ? ExeDir() + L"Config" : app.opt.configDir;
    if (app.configDir.back() == L'\\' || app.configDir.back() == L'/') app.configDir.pop_back();
    std::wstring err;
    if (!Core::Config::LoadSettings(app.configDir + L"\\settings.json", app.settings, err)) {
        app.settingsWarning = err;
        Log(L"%s", err.c_str());
    }
    if (!app.map.Load(ExeDir() + L"Assets\\Map\\region.dlmmap", err)) {
        app.mapWarning = err;
        Log(L"%s", err.c_str());
    }
    double minInterval = 1e9;
    for (const auto& f : app.settings.feeds) minInterval = std::min(minInterval, f.intervalSec);
    app.feedStaleSec = std::max(60.0, (minInterval < 1e8 ? minInterval : 10) * 4);
    app.fullscreen = app.settings.fullscreen && !app.opt.windowed;
    if (!app.opt.roadsFile.empty()) app.settings.roadsTestDir = app.opt.roadsFile;
    app.tracker.Configure(&app.settings);
    app.stylePath = app.configDir + L"\\style.json";
    ReloadStyleIfChanged(app, true);

    if (!app.opt.aeroFile.empty()) {
        if (!app.aero.LoadFile(app.opt.aeroFile, err)) Log(L"aeroapi file: %s", err.c_str());
    } else if (app.settings.aeroapi.enabled && !shot && !app.opt.demo) {
        app.aero.Start(app.settings);  // screenshots never spend API credit
    }

    double now = AppClock::Now();
    app.started = now;
    if (app.settings.overheadRoutes && app.settings.showOtherTraffic && !shot) app.routes.Start();  // screenshots resolve inline
    if (!shot) app.roads.Start(app.settings);  // real road data in the demo too: it isn't flight data
    if (!shot) app.news.Start(app.settings);
    if (app.opt.demo) {
        app.demo.Build(app.settings);
        app.store.SetDemo(true);
    } else if (!shot) {
        app.tracker.Restore(ReadFlightLog(now));
        app.tracker.OnCompleted(AppendFlightLog);
        PruneTrackLogs(now);
        app.tracker.RestoreTracks(LocalDateOf(now).Key(), ReadTrackLog(LocalDateOf(now)));
        app.tracker.OnTrackPoint(AppendTrackPoint);
    }
    // The real schedule in both modes; in the demo it's the recorded day's own rotation.
    app.schedulePath = app.configDir + L"\\schedule.json";
    ReloadScheduleIfChanged(app, true);
    if (!app.opt.demo && app.settings.feeds.empty()) Log(L"no ADS-B feeds configured in settings.json");
    if (!shot) {
        if (!app.opt.demo) app.poller.Start(app.settings.feeds, &app.store);
        // Weather, alerts and the northern lights are always live; only aircraft are simulated.
        app.weather.Start(app.settings);
        if (app.settings.weatherAlerts) app.alerts.Start(app.settings);
        if (app.settings.aurora) app.aurora.Start();
    }
    if (app.opt.demo) {
        PrerollDemo(app, now);
        app.store.Ingest(app.demo.Sample(now), L"DEMO", now);
    }

    app.renderer.ForceSoftware(app.opt.software);
    if (!app.renderer.Init()) {
        MessageBoxW(nullptr, L"Could not start Direct3D 11 / Direct2D.", L"DLM Flight Board", MB_ICONERROR);
        return 2;
    }
    if (shot) return RunScreenshot(app);

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.lpszClassName = L"DLMFlightBoard";
    RegisterClassExW(&wc);
    app.hwnd = CreateWindowExW(0, wc.lpszClassName, L"DLM Flight Board", WS_POPUP, 0, 0, 1280, 720, nullptr, nullptr,
                               inst, nullptr);
    if (!app.hwnd) return 3;
    ApplyWindowMode(app);
    BringToFront(app.hwnd);
    if (!app.renderer.AttachWindow(app.hwnd) || !app.scene.Init(&app.renderer, &app.settings, &app.map)) {
        MessageBoxW(app.hwnd, L"Could not create the display surface.", L"DLM Flight Board", MB_ICONERROR);
        return 4;
    }
    if (app.settings.keepAwake) SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    Log(L"started (%s, %ux%u)", app.opt.demo ? L"demo" : L"live", app.renderer.Width(), app.renderer.Height());

    MSG msg{};
    while (app.running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) app.running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!app.running) break;
        if (IsIconic(app.hwnd)) {
            Sleep(100);
            continue;
        }
        if (app.resizePending) {
            app.resizePending = false;
            if (!app.renderer.Resize()) {
                app.scene.ReleaseDeviceResources();
                app.renderer.RecreateDevice();
            }
        }
        now = AppClock::Now();
        Tick(app, now);
        HRESULT hr = RenderFrame(app, now);
        if (hr == D2DERR_RECREATE_TARGET) {
            app.scene.ReleaseDeviceResources();
            if (!app.renderer.RecreateDevice()) Sleep(1000);
            continue;
        }
        hr = app.renderer.Present((UINT)app.settings.syncInterval);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
            app.scene.ReleaseDeviceResources();
            if (!app.renderer.RecreateDevice()) Sleep(1000);
        } else if (hr == DXGI_STATUS_OCCLUDED) {
            Sleep(50);
        } else if (app.scene.Idle()) {
            Sleep(180);  // night screen: the clock only changes once a minute
        }
    }

    SetThreadExecutionState(ES_CONTINUOUS);
    app.poller.Stop();
    app.weather.Stop();
    app.aero.Stop();
    app.alerts.Stop();
    app.aurora.Stop();
    app.roads.Stop();
    app.news.Stop();
    app.routes.Stop();
    if (single) CloseHandle(single);
    return 0;
}
