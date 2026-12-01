#include "Common.hpp"
#include "MineWeather.h"

namespace Features::Weather::Mine
{
    bool HasNow(double now)
    {
        return Now.Time > 0 && Now.TempC > -200 && now - Now.Time < 3 * 3600;
    }

    std::wstring Degrees(double c)
    {
        if (c <= -200)
            return L"—";
        int degrees = static_cast<int>(std::lround(c));
        return (degrees < 0 ? std::wstring(L"−") : std::wstring()) + std::to_wstring(std::abs(degrees)) + L"°";
    }

    // Environment Canada's wind chill: only below 10 °C with at least 5 km/h of wind.
    double FeelsLike(const Observation& obs)
    {
        if (obs.TempC <= -200 || obs.TempC > 10 || obs.WindKmh < 5)
            return obs.TempC;
        double v = std::pow(obs.WindKmh, 0.16);
        return 13.12 + 0.6215 * obs.TempC - 11.37 * v + 0.3965 * obs.TempC * v;
    }

    std::wstring Wind(const Observation& obs)
    {
        if (obs.WindKmh < 0)
            return L"";
        int speed = static_cast<int>(std::lround(obs.WindKmh));
        if (speed < 2)
            return Lang::T(L"calm", L"calme");

        int gust = static_cast<int>(std::lround(obs.GustKmh));
        std::wstring text = obs.WindDir >= 0 ? std::wstring(Lang::Compass8(static_cast<int>(std::floor((obs.WindDir + 22.5) / 45.0)) % 8)) + L" " : L"";
        text += std::to_wstring(speed);
        if (gust > speed + 5)
            text += L"–" + std::to_wstring(gust);
        return text + L" km/h";
    }

    std::wstring Name(const Period& period)
    {
        return Lang::Fr() && !period.NameFr.empty() ? period.NameFr : period.NameEn;
    }

    std::wstring Summary(const Period& period)
    {
        return Lang::Fr() && !period.SummaryFr.empty() ? period.SummaryFr : period.SummaryEn;
    }
}
