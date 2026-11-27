#pragma once

#include <cmath>

#include "Common/Math/Vector3.h"

namespace rei::physics
{
    inline bool IsValidQueryRadius(const f32 radius)
    {
        return std::isnormal(radius) && radius > 0.0f;
    }

    inline bool IsFinite(const math::Vector3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }
}
