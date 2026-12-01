#include "Common.hpp"
#include "Window.h"
#include "Options.h"

#include "FileManager/Settings.h"

namespace Main::Window
{
    static constexpr const wchar_t* ClassName = L"DLMFlightBoard";

    HWND Handle = nullptr;
    bool Fullscreen = true;
    bool ResizePending = false;
    bool Running = true;

    static std::deque<POINT> s_Clicks;
    static std::deque<WPARAM> s_Keys;

    static RECT MonitorRect(int index)
    {
        struct Found
        {
            std::vector<RECT> Rects;
        } found;
        EnumDisplayMonitors(
            nullptr, nullptr,
            [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL
            {
                MONITORINFO mi{sizeof(mi)};
                GetMonitorInfoW(m, &mi);
                auto* f = reinterpret_cast<Found*>(p);
                if (mi.dwFlags & MONITORINFOF_PRIMARY)
                    f->Rects.insert(f->Rects.begin(), mi.rcMonitor);
                else
                    f->Rects.push_back(mi.rcMonitor);
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&found));
        if (found.Rects.empty())
            return {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
        if (index < 0 || index >= static_cast<int>(found.Rects.size()))
            index = 0;
        return found.Rects[index];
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

    bool ShowExisting()
    {
        HWND other = FindWindowW(ClassName, nullptr);
        if (!other)
            return false;

        BringToFront(other);
        return true;
    }

    void ApplyMode()
    {
        int monitor = g_Options.Monitor >= 0 ? g_Options.Monitor : Config::g_Settings.Monitor;
        RECT mr = MonitorRect(monitor);
        if (Fullscreen)
        {
            SetWindowLongPtrW(Handle, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(Handle, HWND_TOP, mr.left, mr.top, mr.right - mr.left, mr.bottom - mr.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            return;
        }

        SetWindowLongPtrW(Handle, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        int w = std::min<int>(1600, (mr.right - mr.left) * 9 / 10);
        int h = w * 9 / 16;
        if (g_Options.SizeSet)
        { // --windowed --size 1920x1080: an exact canvas (testing a VM / VNC size)
            w = static_cast<int>(g_Options.ShotWidth);
            h = static_cast<int>(g_Options.ShotHeight);
        }
        RECT rc{0, 0, w, h};
        AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
        int ww = rc.right - rc.left, wh = rc.bottom - rc.top;
        SetWindowPos(Handle, HWND_NOTOPMOST, mr.left + ((mr.right - mr.left) - ww) / 2, mr.top + ((mr.bottom - mr.top) - wh) / 2, ww, wh,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
    {
        switch (msg)
        {
            case WM_SIZE:
                ResizePending = true;
                return 0;
            case WM_LBUTTONDOWN:
                if (g_Options.Debug)
                    s_Clicks.push_back({(short)LOWORD(lp), (short)HIWORD(lp)});
                return 0;
            case WM_KEYDOWN:
                if (g_Options.Debug && wp != VK_ESCAPE && wp != VK_F11)
                    s_Keys.push_back(wp);
                if (wp == VK_ESCAPE)
                {
                    DestroyWindow(hwnd);
                    return 0;
                }
                if (wp == VK_F11 && Handle)
                {
                    Fullscreen = !Fullscreen;
                    ApplyMode();
                    return 0;
                }
                break;
            case WM_SETCURSOR:
                if (Fullscreen && Config::g_Settings.HideCursor && LOWORD(lp) == HTCLIENT)
                {
                    SetCursor(nullptr);
                    return TRUE;
                }
                break;
            case WM_DISPLAYCHANGE:
                if (Fullscreen && Handle)
                    ApplyMode();
                return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_DESTROY:
                Running = false;
                PostQuitMessage(0);
                return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    bool Create(HINSTANCE instance)
    {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = WndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
        wc.lpszClassName = ClassName;
        RegisterClassExW(&wc);

        Handle = CreateWindowExW(0, ClassName, L"DLM Flight Board", WS_POPUP, 0, 0, 1280, 720, nullptr, nullptr, instance, nullptr);
        if (!Handle)
            return false;

        ApplyMode();
        BringToFront(Handle);
        return true;
    }

    bool TakeClick(POINT& p)
    {
        if (s_Clicks.empty())
            return false;
        p = s_Clicks.front();
        s_Clicks.pop_front();
        return true;
    }

    bool TakeKey(WPARAM& key)
    {
        if (s_Keys.empty())
            return false;
        key = s_Keys.front();
        s_Keys.pop_front();
        return true;
    }

    bool CursorPos(POINT& p)
    {
        RECT rc;
        if (!Handle || !GetCursorPos(&p) || !ScreenToClient(Handle, &p) || !GetClientRect(Handle, &rc))
            return false;
        return p.x >= 0 && p.y >= 0 && p.x < rc.right && p.y < rc.bottom;
    }

    void PumpMessages()
    {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                Running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}
