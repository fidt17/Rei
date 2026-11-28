#pragma once

#include <cmath>
#include <optional>

#include "Common/Math/Vector3.h"
#include "Bodies/BodyTransform.h"
#include "Bodies/PhysicsMaterialProperties.h"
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

    inline bool IsValidHalfExtents(const math::Vector3& extents)
    {
        return IsFinite(extents) && extents.x > 0 && extents.y > 0 && extents.z > 0;
    }

    inline bool IsUnitRotation(const glm::quat& rotation)
    {
        constexpr f32 TOLERANCE = 1e-6f;
        return std::abs(glm::dot(rotation, rotation) - 1.0f) <= TOLERANCE;
    }

    inline std::optional<f32> GetCapsuleCylinderHalfHeight(const f32 radius, const f32 height, const glm::quat& rotation)
    {
        if (!IsValidQueryRadius(radius) || !std::isfinite(height) || height * 0.5f < radius || !IsUnitRotation(rotation))
            return std::nullopt;
        return height * 0.5f - radius;
    }

    inline bool IsValidBodyTransform(const BodyTransform& transform)
    {
        return IsFinite(transform.Position) && IsUnitRotation(transform.Rotation);
    }

    inline bool IsValidPhysicsMaterial(const PhysicsMaterialProperties& material)
    {
        return std::isfinite(material.Friction) && material.Friction >= 0.0f &&
            material.Bounciness >= 0.0f && material.Bounciness <= 1.0f;
    }
}
