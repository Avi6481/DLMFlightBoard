#include "Common.hpp"
#include "Daylight.h"

#include "FileManager/Settings.h"

namespace Features::Roads::Daylight
{
    static constexpr double CivilDuskDeg = -6;

    static int s_Day = 0;
    static std::vector<double> s_Dusk;
    static std::vector<double> s_Dawn;

    void Update(double now)
    {
        const auto& routes = Config::g_Settings.RoadRoutes;
        int dayKey = LocalDateOf(now).Key();
        if (s_Day == dayKey && s_Dusk.size() == routes.size())
            return;

        s_Day = dayKey;
        s_Dusk.assign(routes.size(), 0);
        s_Dawn.assign(routes.size(), 0);
        double noon = LocalEpoch(LocalDateOf(now), 12 * 60);

        for (size_t i = 0; i < routes.size(); ++i)
        {
            const auto& box = routes[i].Box;
            Geo::LL middle{(box[0] + box[2]) / 2, (box[1] + box[3]) / 2};

            for (double t = noon; t < noon + 14 * 3600; t += 60)
            {
                if (Geo::SunElevationDeg(middle, t) < CivilDuskDeg)
                {
                    s_Dusk[i] = t;
                    break;
                }
            }

            for (double t = s_Dusk[i] + 3600; s_Dusk[i] > 0 && t < s_Dusk[i] + 20 * 3600; t += 60)
            {
                if (Geo::SunElevationDeg(middle, t) > CivilDuskDeg)
                {
                    s_Dawn[i] = t;
                    break;
                }
            }
        }
    }

    std::wstring Text(size_t route, double now)
    {
        if (route >= s_Dusk.size() || s_Dusk[route] <= 0)
            return L"";

        bool dark = now >= s_Dusk[route] && (s_Dawn[route] <= 0 || now < s_Dawn[route]);
        if (dark && s_Dawn[route] > 0)
            return Lang::T(L"Dark until ", L"Nuit jusqu'à ") + FormatHHMM(s_Dawn[route]);

        return Lang::T(L"Dark at ", L"Nuit à ") + FormatHHMM(s_Dusk[route]);
    }
}
