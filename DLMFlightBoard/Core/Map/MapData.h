#pragma once
#include <cstdint>
#include <string>
#include <vector>

// Basemap layers produced by tools/build_map.py (.dlmmap).
enum MapLayerId : uint8_t { kLand = 1, kLakes = 2, kRivers = 3, kBorders = 4, kRoads = 5, kPlaces = 6 };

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
    const MapLayer* Layer(uint8_t id) const;
    bool Empty() const { return layers_.empty(); }

private:
    std::vector<MapLayer> layers_;
};
