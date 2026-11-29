#include "Core/Map/MapData.h"

#include <cstring>

#include "Core/Common/Common.h"
#include "Core/Config/Config.h"

namespace Core::Map
{
    struct Reader
    {
        const uint8_t* P;
        const uint8_t* End;
        bool Ok = true;
        template <typename T>
        T Get()
        {
            T v{};
            if (End - P < (ptrdiff_t)sizeof(T))
            {
                Ok = false;
                return v;
            }
            memcpy(&v, P, sizeof(T));
            P += sizeof(T);
            return v;
        }
        std::string Str(size_t n)
        {
            if ((size_t)(End - P) < n)
            {
                Ok = false;
                return {};
            }
            std::string s((const char*)P, n);
            P += n;
            return s;
        }
    };

    bool MapData::Load(const std::wstring& path, std::wstring& err)
    {
        std::string bytes;
        if (!ReadFileUtf8(path, bytes))
        {
            err = L"map file not found: " + path;
            return false;
        }
        Reader r{(const uint8_t*)bytes.data(), (const uint8_t*)bytes.data() + bytes.size()};
        if (bytes.size() < 12 || memcmp(bytes.data(), "DLMMAP1\0", 8) != 0)
        {
            err = L"not a .dlmmap file: " + path;
            return false;
        }
        r.P += 8;
        uint32_t layerCount = r.Get<uint32_t>();
        std::vector<MapLayer> layers;
        for (uint32_t li = 0; li < layerCount && r.Ok; ++li)
        {
            MapLayer l;
            l.Id = r.Get<uint8_t>();
            l.Geom = r.Get<uint8_t>();
            uint32_t fc = r.Get<uint32_t>();
            l.Features.reserve(fc);
            for (uint32_t fi = 0; fi < fc && r.Ok; ++fi)
            {
                MapFeature f;
                f.Klass = r.Get<uint8_t>();
                uint16_t nameLen = r.Get<uint16_t>();
                f.Name = Widen(r.Str(nameLen));
                f.Value = r.Get<uint32_t>();
                uint32_t pc = r.Get<uint32_t>();
                f.Parts.resize(pc);
                for (uint32_t pi = 0; pi < pc && r.Ok; ++pi)
                {
                    uint32_t n = r.Get<uint32_t>();
                    if ((size_t)(r.End - r.P) < (size_t)n * 8)
                    {
                        r.Ok = false;
                        break;
                    }
                    f.Parts[pi].resize(n);
                    memcpy(f.Parts[pi].data(), r.P, (size_t)n * 8);
                    r.P += (size_t)n * 8;
                }
                l.Features.push_back(std::move(f));
            }
            layers.push_back(std::move(l));
        }
        if (!r.Ok)
        {
            err = L"map file is truncated: " + path;
            return false;
        }
        m_Layers = std::move(layers);
        return true;
    }

    const MapLayer* MapData::Layer(MapLayerId id) const
    {
        for (const auto& l : m_Layers)
            if (l.Id == static_cast<uint8_t>(id))
                return &l;
        return nullptr;
    }
}
