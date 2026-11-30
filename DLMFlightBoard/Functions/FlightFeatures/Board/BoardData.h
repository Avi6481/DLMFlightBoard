#pragma once
#include "Functions/FlightFeatures/FlightTypes.h"

// What the views read about flights. The tracker builds the same board in English and French;
// the screen shows one and cross-fades when it switches.
namespace Features::Flights::BoardData
{
    extern ViewModel English;
    extern ViewModel French;

    const ViewModel& Current(); // the one in the language on screen

    void Step(double now, const std::vector<Aircraft>& traffic); // one tracker update; what happened becomes notifications
    void Rebuild(double now);
    void Tick(double now);
}
