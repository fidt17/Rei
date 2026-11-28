#pragma once

#include "Common/Math/Ray.h"
#include "Modules/Physics/PhysicsValidation.h"

namespace rei::physics
{
    inline std::optional<math::Ray> GetUnitCastRay(const math::Ray& ray, const f32 maxDistance, const std::optional<u32> layerMask)
    {
        if (layerMask == 0 || !std::isfinite(maxDistance) || maxDistance <= 0.0f) return std::nullopt;
        if (!IsFinite(ray.Origin) || !IsFinite(ray.Direction)) return std::nullopt;

        const auto& direction = ray.Direction;
        const f64 length = std::hypot(static_cast<f64>(direction.x), direction.y, direction.z);
        if (length == 0.0) return std::nullopt;

        return math::Ray{ray.Origin, {
            static_cast<f32>(direction.x / length),
            static_cast<f32>(direction.y / length),
            static_cast<f32>(direction.z / length)
        }};
    }

    inline std::optional<math::Ray> ValidateSphereCast(const math::Ray& ray, const f32 radius, const f32 maxDistance,
        const std::optional<u32> layerMask)
    {
        if (!IsValidQueryRadius(radius)) return std::nullopt;
        return GetUnitCastRay(ray, maxDistance, layerMask);
    }

    inline std::optional<math::Ray> ValidateBoxCast(const math::Ray& ray, const math::Vector3& halfExtents,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask)
    {
        if (!IsValidHalfExtents(halfExtents) || !IsUnitRotation(rotation)) return std::nullopt;
        return GetUnitCastRay(ray, maxDistance, layerMask);
    }

    struct CapsuleCastGeometry
    {
        math::Ray Ray;
        f32 CylinderHalfHeight;
    };

    inline std::optional<CapsuleCastGeometry> ValidateCapsuleCast(const math::Ray& ray, const f32 radius, const f32 height,
        const glm::quat& rotation, const f32 maxDistance, const std::optional<u32> layerMask)
    {
        const auto cylinderHalfHeight = GetCapsuleCylinderHalfHeight(radius, height, rotation);
        if (!cylinderHalfHeight) return std::nullopt;
        const auto unitRay = GetUnitCastRay(ray, maxDistance, layerMask);
        if (!unitRay) return std::nullopt;
        return CapsuleCastGeometry{*unitRay, *cylinderHalfHeight};
    }
}
