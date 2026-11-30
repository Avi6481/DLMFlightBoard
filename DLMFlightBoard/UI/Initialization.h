#pragma once

namespace UI::Initialization
{
    bool Initialize();       // fonts, line styles and shapes: once, when the renderer has a device
    void InitializeStyles(); // every widget's and panel's style, from Style and Layout
}
