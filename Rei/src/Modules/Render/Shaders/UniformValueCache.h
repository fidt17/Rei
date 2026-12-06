#pragma once
#include "Common/Primitives.h"
#include <cstddef>
#include <cstring>
#include <vector>

namespace rei::render
{
    class UniformValueCache
    {
    public:
        enum class Kind : u8 { Unknown, Int, Float, Vector3, Color, Matrix4 };

        u64 GetRevision() const { return _revision; }

        bool Update(i32 location, Kind kind, const void* value, size_t bytes)
        {
            if (const auto count = static_cast<size_t>(location) + 1; count > _values.size()) _values.resize(count);

            auto& entry = _values[location];
            if (entry.Type == kind && std::memcmp(entry.Bytes, value, bytes) == 0) return false;
            entry.Type = kind;
            std::memcpy(entry.Bytes, value, bytes);
            ++_revision;
            return true;
        }

        void Invalidate(i32 location)
        {
            if (static_cast<size_t>(location) >= _values.size() || _values[location].Type == Kind::Unknown) return;
            _values[location].Type = Kind::Unknown;
            ++_revision;
        }

        void Clear()
        {
            _values.clear();
            ++_revision;
        }

    private:
        struct Value
        {
            Kind Type = Kind::Unknown;
            u8 Bytes[4 * sizeof(f32)] = {};
        };

        std::vector<Value> _values;
        u64 _revision = 0;
    };
}
