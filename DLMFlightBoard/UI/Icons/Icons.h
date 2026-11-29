#pragma once
// Line icons on a 24 x 24 grid, drawn as Direct2D geometry so they stay sharp at any size.
// Shapes follow the Lucide icon set (https://lucide.dev, ISC licence): 2-unit strokes, round
// caps and joins. Geometry is built once; drawing is a transform + DrawGeometry.
#include <d2d1_1.h>

#include <string>

#include "Core/Common/Common.h"

namespace UI::Icons
{
    enum class Icon
    {
        Sun,
        Moon,
        SunCloud,
        MoonCloud,
        Cloud,
        Overcast,
        Rain,
        Drizzle,
        Snow,
        Ice,
        Thunder,
        Fog,
        Wind,
        WindArrow, // points up; rotate to the direction the wind blows toward
        Clock,
        Check,
        Cross,
        Warning,
        Aurora,
        Camera,
        Count
    };

    class IconSet
    {
    public:
        bool Init(ID2D1Factory1* f);
        void Reset();
        // Strokes, and the closed shapes that are filled (only the wind arrow).
        ID2D1PathGeometry* Stroke(Icon i) const
        {
            return m_Stroke[(int)i].Get();
        }
        ID2D1PathGeometry* Fill(Icon i) const
        {
            return m_Fill[(int)i].Get();
        }

    private:
        ComPtr<ID2D1PathGeometry> m_Stroke[(int)Icon::Count];
        ComPtr<ID2D1PathGeometry> m_Fill[(int)Icon::Count];
    };

    // Weather icon for a METAR: first weather group, else cloud cover; day or night by the sun.
    Icon WeatherIcon(const std::string& wx, const std::string& cover, bool day);
}
