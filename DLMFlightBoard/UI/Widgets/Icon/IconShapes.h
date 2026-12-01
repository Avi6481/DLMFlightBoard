#pragma once
// Line icons on a 24 x 24 grid, kept as Direct2D geometry so they stay sharp at any size.
// Shapes follow the Lucide icon set (https://lucide.dev, ISC licence): 2-unit strokes, round
// caps and joins.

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

    bool InitializeShapes();

    // Strokes, and the closed shapes that are filled as well (only the wind arrow).
    ID2D1PathGeometry* Stroke(Icon icon);
    ID2D1PathGeometry* Fill(Icon icon);

    // Weather icon for a METAR: first weather group, else cloud cover; day or night by the sun.
    Icon WeatherIcon(const std::string& wx, const std::string& cover, bool day);

    // Weather icon for an Environment Canada icon code (weather.gc.ca/weathericons/NN.gif).
    Icon CanadaIcon(int code);
}
