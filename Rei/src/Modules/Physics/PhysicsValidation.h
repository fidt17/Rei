#pragma once

#include <cmath>

#include "Common/Math/Vector3.h"
#include "glm/gtc/quaternion.hpp"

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

    inline bool IsUnitRotation(const glm::quat& rotation)
    {
        constexpr f32 TOLERANCE = 1e-6f;
        return std::abs(glm::dot(rotation, rotation) - 1.0f) <= TOLERANCE;
    }
}
