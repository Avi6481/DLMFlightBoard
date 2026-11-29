#include "Core/Map/MapData.h"

#include <cstring>

#include "Core/Common/Common.h"
#include "Core/Config/Config.h"

namespace Core::Map
{

namespace {
struct Reader {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true;
    template <typename T>
    T Get() {
        T v{};
        if (end - p < (ptrdiff_t)sizeof(T)) {
            ok = false;
            return v;
        }
        memcpy(&v, p, sizeof(T));
        p += sizeof(T);
        return v;
    }
    std::string Str(size_t n) {
        if ((size_t)(end - p) < n) {
            ok = false;
            return {};
        }
        std::string s((const char*)p, n);
        p += n;
        return s;
    }
};
}  // namespace

bool MapData::Load(const std::wstring& path, std::wstring& err) {
    std::string bytes;
    if (!ReadFileUtf8(path, bytes)) {
        err = L"map file not found: " + path;
        return false;
    }
    Reader r{(const uint8_t*)bytes.data(), (const uint8_t*)bytes.data() + bytes.size()};
    if (bytes.size() < 12 || memcmp(bytes.data(), "DLMMAP1\0", 8) != 0) {
        err = L"not a .dlmmap file: " + path;
        return false;
    }
    r.p += 8;
    uint32_t layerCount = r.Get<uint32_t>();
    std::vector<MapLayer> layers;
    for (uint32_t li = 0; li < layerCount && r.ok; ++li) {
        MapLayer L;
        L.id = r.Get<uint8_t>();
        L.geom = r.Get<uint8_t>();
        uint32_t fc = r.Get<uint32_t>();
        L.features.reserve(fc);
        for (uint32_t fi = 0; fi < fc && r.ok; ++fi) {
            MapFeature f;
            f.klass = r.Get<uint8_t>();
            uint16_t nameLen = r.Get<uint16_t>();
            f.name = Widen(r.Str(nameLen));
            f.value = r.Get<uint32_t>();
            uint32_t pc = r.Get<uint32_t>();
            f.parts.resize(pc);
            for (uint32_t pi = 0; pi < pc && r.ok; ++pi) {
                uint32_t n = r.Get<uint32_t>();
                if ((size_t)(r.end - r.p) < (size_t)n * 8) {
                    r.ok = false;
                    break;
                }
                f.parts[pi].resize(n);
                memcpy(f.parts[pi].data(), r.p, (size_t)n * 8);
                r.p += (size_t)n * 8;
            }
            L.features.push_back(std::move(f));
        }
        layers.push_back(std::move(L));
    }
    if (!r.ok) {
        err = L"map file is truncated: " + path;
        return false;
    }
    layers_ = std::move(layers);
    return true;
}

const MapLayer* MapData::Layer(MapLayerId id) const {
    for (const auto& l : layers_)
        if (l.id == static_cast<uint8_t>(id)) return &l;
    return nullptr;
}
}
