#pragma once

namespace UI
{
    bool Initialize();             // once the renderer has a device
    HRESULT Render(double now);    // one frame of the whole screen
    void ReleaseDeviceResources(); // the graphics device was lost
    void StyleChanged();           // style.json was saved: colours and sizes may all be different

    bool Idle(); // the night screen is fully up: the app can draw far fewer frames

    // --debug: show one screen whatever the flights say. Auto goes back to the normal rules.
    enum class Screen
    {
        Auto,
        Board,
        Quiet,
        Night
    };
    void ForceScreen(Screen screen);
    Screen ForcedScreen();

    // --debug: "en", "fr" or "alternate" in place of settings.json. Empty goes back to the setting.
    void ForceLanguage(const std::string& language);
    const std::string& ForcedLanguage();
}
