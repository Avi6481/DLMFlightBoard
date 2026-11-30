#pragma once

// Config\style.json is the live tuning file: every colour, speed and size can be overridden
// there, and saving it restyles the TV within a second.
namespace UI::Style
{
    void LoadStyleFile(const std::wstring& configDir); // the defaults, then the file on top
    void TickStyleFile(double now);
}
