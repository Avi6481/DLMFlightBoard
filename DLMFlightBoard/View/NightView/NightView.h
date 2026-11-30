#pragma once

// The quiet screen between 21:00 and 05:00 when nothing is flying: no map, no board. A dim
// clock, the next departure and anything worth knowing about the night ahead. The whole picture
// wanders a few pixels so nothing burns into the TV.
namespace View::Night
{
    void View();

    void ClockView(float centerX, float top);        // the mine's name, the time and the date
    float DepartureView(float centerX, float top);   // the next departure, or the day's last flight; returns where it ends
    void NoticesView(float centerX, float baseline); // northern lights and weather warnings
}
