#pragma once

#include <variant>

#include "Common/Math/Vector3.h"

namespace rei::physics
{
    struct BoxShape
    {
        math::Vector3 HalfExtents;
        math::Vector3 Center;

        bool operator==(const BoxShape& other) const
        {
            return glm::vec3(HalfExtents) == glm::vec3(other.HalfExtents) && glm::vec3(Center) == glm::vec3(other.Center);
        }
    };

    struct SphereShape
    {
        f32 Radius;
        math::Vector3 Center;

        bool operator==(const SphereShape& other) const
        {
            return Radius == other.Radius && glm::vec3(Center) == glm::vec3(other.Center);
        }
    };

    struct CapsuleShape
    {
        f32 Radius;
        f32 CylinderHalfHeight;
        math::Vector3 Center;

        bool operator==(const CapsuleShape& other) const
        {
            return Radius == other.Radius && CylinderHalfHeight == other.CylinderHalfHeight &&
                glm::vec3(Center) == glm::vec3(other.Center);
        }
    };

    using BodyShape = std::variant<BoxShape, SphereShape, CapsuleShape>;
}
