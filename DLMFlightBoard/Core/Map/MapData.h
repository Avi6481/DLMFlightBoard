#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace Core::Map
{

// Basemap layers produced by tools/build_map.py (.dlmmap).
enum class MapLayerId : uint8_t
{
    Land = 1,
    Lakes = 2,
    Rivers = 3,
    Borders = 4,
    Roads = 5,
    Places = 6
};

struct MapPoint {
    float lon, lat;
};

struct MapFeature {
    uint8_t klass = 0;   // scalerank / road class / border level
    std::wstring name;
    uint32_t value = 0;  // population for places
    std::vector<std::vector<MapPoint>> parts;
};

struct MapLayer {
    uint8_t id = 0, geom = 0;  // geom: 1 polygon, 2 line, 3 point
    std::vector<MapFeature> features;
};

class MapData {
public:
    bool Load(const std::wstring& path, std::wstring& err);
    const MapLayer* Layer(MapLayerId id) const;
    bool Empty() const { return layers_.empty(); }

private:
    std::vector<MapLayer> layers_;
};
}
