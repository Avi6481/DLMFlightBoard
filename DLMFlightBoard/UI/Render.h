#pragma once

namespace UI
{
    bool Initialize();             // once the renderer has a device
    HRESULT Render(double now);    // one frame of the whole screen
    void ReleaseDeviceResources(); // the graphics device was lost
    void StyleChanged();           // style.json was saved: colours and sizes may all be different

    bool Idle(); // the night screen is fully up: the app can draw far fewer frames
}
