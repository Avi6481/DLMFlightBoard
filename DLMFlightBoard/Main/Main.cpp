// DLM Flight Board - waiting-room flight display for Detour Lake Mine (CDT9).
// Direct3D 11 swap chain + Direct2D/DirectWrite rendering, live ADS-B tracking.
//
// Where things are:
//   Functions\  where the data comes from: flights, weather, roads, news (one feature per file)
//   UI\         how things are drawn: Core, Style, Widgets, Panels
//   View\       what is on the screen: the board, the map, the roads band, the night screen

#include "Common.hpp"
#include "Options.h"
#include "Window.h"

#include "App/Renderer.h"
#include "FileManager/Settings.h"
#include "Functions/Features.h"
#include "Functions/FlightFeatures/Demo/Demo.h"
#include "Functions/Globals/Warnings.h"
#include "Functions/MapFeatures/Region/MapData.h"
#include "UI/Render.h"
#include "UI/Style/StyleFile.h"

using namespace Main;

// Reads the files next to the exe. Anything wrong with them is shown on screen, not just logged.
static std::wstring LoadFiles()
{
    std::wstring configDir = g_Options.ConfigDir.empty() ? ExeDir() + L"Config" : g_Options.ConfigDir;
    if (configDir.back() == L'\\' || configDir.back() == L'/')
        configDir.pop_back();

    std::wstring err;
    if (!Config::LoadSettings(configDir + L"\\settings.json", Config::g_Settings, err))
    {
        Features::Warnings::Settings = err;
        Log(L"%s", err.c_str());
    }
    if (!Features::Map::g_Region.Load(ExeDir() + L"Assets\\Map\\region.dlmmap", err))
    {
        Features::Warnings::Map = err;
        Log(L"%s", err.c_str());
    }
    if (!g_Options.RoadsFile.empty())
        Config::g_Settings.RoadsTestDir = g_Options.RoadsFile;

    UI::Style::LoadStyleFile(configDir);
    return configDir;
}

static void SetClock(bool screenshot)
{
    if (g_Options.Demo)
    {
        // The demo replays a recorded day: the clock runs on that day's timeline.
        int start = g_Options.DemoAt >= 0 ? g_Options.DemoAt : Features::Flights::Demo::DefaultStartMinutes();
        AppClock::SetOffset(LocalEpoch(Features::Flights::Demo::ReplayDay(), start) - AppClock::RealNow());
    }
    if (g_Options.AtMinutes != 0)
        AppClock::SetFixed(AppClock::RealNow() + g_Options.AtMinutes * 60);
    if (screenshot)
        AppClock::SetFixed(AppClock::Now());
}

// --screenshot: ask every source once, then draw the last few seconds frame by frame so
// entrances, typing and glides play out exactly as they would on the TV.
static int RunScreenshot()
{
    if (!App::g_Renderer.CreateOffscreen(g_Options.ShotWidth, g_Options.ShotHeight))
        return 3;
    if (!UI::Initialize())
        return 4;

    double now = AppClock::Now();
    Features::FetchOnce(now);

    HRESULT hr = S_OK;
    for (int i = 0; i <= 50 && SUCCEEDED(hr); ++i)
        hr = UI::Render(now - 5.0 + i * 0.1);
    if (FAILED(hr))
        return 5;
    if (!App::g_Renderer.SavePng(g_Options.Screenshot))
        return 6;

    Log(L"screenshot written: %s", g_Options.Screenshot.c_str());
    return 0;
}

static void RecoverDevice()
{
    UI::ReleaseDeviceResources();
    if (!App::g_Renderer.RecreateDevice())
        Sleep(1000);
}

static void RunLoop()
{
    while (Window::Running)
    {
        Window::PumpMessages();
        if (!Window::Running)
            break;

        if (IsIconic(Window::Handle))
        {
            Sleep(100);
            continue;
        }
        if (Window::ResizePending)
        {
            Window::ResizePending = false;
            if (!App::g_Renderer.Resize())
            {
                UI::ReleaseDeviceResources();
                App::g_Renderer.RecreateDevice();
            }
        }

        double now = AppClock::Now();
        Features::Tick(now);
        UI::Style::TickStyleFile(now);

        HRESULT hr = UI::Render(now);
        if (hr == D2DERR_RECREATE_TARGET)
        {
            RecoverDevice();
            continue;
        }

        hr = App::g_Renderer.Present(static_cast<UINT>(Config::g_Settings.SyncInterval));
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
            RecoverDevice();
        else if (hr == DXGI_STATUS_OCCLUDED)
            Sleep(50);
        else if (UI::Idle())
            Sleep(180); // night screen: the clock only changes once a minute
    }
}

static int Run(HINSTANCE instance)
{
    ParseOptions();
    const bool screenshot = !g_Options.Screenshot.empty();

    HANDLE single = nullptr;
    if (!screenshot)
    {
        single = CreateMutexW(nullptr, TRUE, L"Local\\DLMFlightBoard.SingleInstance");
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            Window::ShowExisting(); // maybe behind other windows: show that one instead of a second copy
            return 0;
        }
    }

    SetClock(screenshot);
    const std::wstring configDir = LoadFiles();
    Window::Fullscreen = Config::g_Settings.Fullscreen && !g_Options.Windowed;

    Features::Start(configDir, screenshot);

    App::g_Renderer.ForceSoftware(g_Options.Software);
    if (!App::g_Renderer.Init())
    {
        MessageBoxW(nullptr, L"Could not start Direct3D 11 / Direct2D.", L"DLM Flight Board", MB_ICONERROR);
        return 2;
    }
    if (screenshot)
        return RunScreenshot();

    if (!Window::Create(instance))
        return 3;
    if (!App::g_Renderer.AttachWindow(Window::Handle) || !UI::Initialize())
    {
        MessageBoxW(Window::Handle, L"Could not create the display surface.", L"DLM Flight Board", MB_ICONERROR);
        return 4;
    }
    if (Config::g_Settings.KeepAwake)
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    Log(L"started (%s, %ux%u)", g_Options.Demo ? L"demo" : L"live", App::g_Renderer.Width(), App::g_Renderer.Height());

    RunLoop();

    SetThreadExecutionState(ES_CONTINUOUS);
    Features::Stop();
    if (single)
        CloseHandle(single);
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int rc = Run(instance);
    UI::ReleaseDeviceResources();
    App::g_Renderer.Shutdown(); // WIC is real COM: it has to go before COM shuts down
    CoUninitialize();
    return rc;
}
