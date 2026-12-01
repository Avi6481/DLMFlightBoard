#include "Common.hpp"
#include "Options.h"

#include <shellapi.h>

namespace Main
{
    Options g_Options;

    void ParseOptions()
    {
        Options& o = g_Options;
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
            else if (a == L"--debug")
                o.Debug = true;
            else if (a == L"--software")
                o.Software = true;
            else if (a == L"--monitor")
                o.Monitor = _wtoi(next().c_str());
            else if (a == L"--config")
                o.ConfigDir = next();
            else if (a == L"--screenshot")
                o.Screenshot = next();
            else if (a == L"--size")
                o.SizeSet = swscanf_s(next().c_str(), L"%ux%u", &o.ShotWidth, &o.ShotHeight) == 2;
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
    }
}
