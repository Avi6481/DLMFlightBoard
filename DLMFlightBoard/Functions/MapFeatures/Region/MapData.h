#pragma once

namespace Features::Map
{
    // Basemap layers produced by Tools/build_map.py (.dlmmap).
    enum class MapLayerId : uint8_t
    {
        Land = 1,
        Lakes = 2,
        Rivers = 3,
        Borders = 4,
        Roads = 5,
        Places = 6
    };

    struct MapPoint
    {
        float Lon, Lat;
    };

    struct MapFeature
    {
        uint8_t Klass = 0; // scalerank / road class / border level
        std::wstring Name;
        uint32_t Value = 0; // population for places
        std::vector<std::vector<MapPoint>> Parts;
    };

    struct MapLayer
    {
        uint8_t Id = 0, Geom = 0; // geom: 1 polygon, 2 line, 3 point
        std::vector<MapFeature> Features;
    };

    class MapData
    {
    public:
        bool Load(const std::wstring& path, std::wstring& err);
        const MapLayer* Layer(MapLayerId id) const;
        bool Empty() const
        {
            return m_Layers.empty();
        }

    private:
        std::vector<MapLayer> m_Layers;
    };

    extern MapData g_Region; // Assets\Map\region.dlmmap, loaded once at start-up
}
