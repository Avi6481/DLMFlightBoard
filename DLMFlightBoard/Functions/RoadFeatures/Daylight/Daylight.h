#pragma once

// When it gets dark along each stretch of road today (civil dusk at the middle of the stretch).
namespace Features::Roads::Daylight
{
    void Update(double now);                     // worked out once a day
    std::wstring Text(size_t route, double now); // "Dark at 17:23" / "Dark until 07:40"; empty when unknown
}
