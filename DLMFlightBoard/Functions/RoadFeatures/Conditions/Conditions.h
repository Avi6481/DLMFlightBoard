#pragma once
#include "RoadTypes.h"

// Ontario 511 (511on.ca, free developer key): road conditions, closures and highway cameras for
// the drives home from Timmins, Cochrane, North Bay and Sudbury. Polls well under the API's
// limit of 10 calls a minute: 4 calls every 10 minutes, the camera list twice a day.
namespace Features::Roads::Conditions
{
    extern RoadSnapshot Latest; // what the views read

    bool Enabled(); // switched on in settings.json, with a key and at least one stretch

    void Start();
    void Stop();
    bool FetchOnce(bool withImages); // synchronous (screenshots)
    void CheckNow(); // ask the source again now (debug panel)
    void Refresh();
    void Tick(double now);
}
