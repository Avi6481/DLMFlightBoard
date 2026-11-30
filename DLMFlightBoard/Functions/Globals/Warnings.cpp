#include "Common.hpp"
#include "Warnings.h"

namespace Features::Warnings
{
    std::wstring Schedule;
    std::wstring Settings;
    std::wstring Style;
    std::wstring Map;

    const std::wstring& Current()
    {
        if (!Schedule.empty())
            return Schedule;

        if (!Settings.empty())
            return Settings;

        if (!Style.empty())
            return Style;

        return Map;
    }
}
