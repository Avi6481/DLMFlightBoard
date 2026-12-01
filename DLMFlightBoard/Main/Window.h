#pragma once

// The one window the board lives in: full screen on the TV, or a normal window with --windowed.
// F11 switches between the two and Esc quits.
namespace Main::Window
{
    extern HWND Handle;
    extern bool Fullscreen;
    extern bool ResizePending; // the size changed: the renderer has to follow
    extern bool Running;       // false once the window is closed

    bool Create(HINSTANCE instance);
    void ApplyMode();    // full screen or windowed, on the monitor from the settings
    bool ShowExisting(); // the board is already running: bring that one to the front instead
    void PumpMessages();

    // --debug input: clicks (window pixels) and key presses, oldest first, each taken once.
    bool TakeClick(POINT& p);
    bool TakeKey(WPARAM& key);
    bool CursorPos(POINT& p); // false when the pointer is outside the window
}
