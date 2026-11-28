#pragma once

#include <optional>
#include <variant>
#include <vector>

#include "glm/gtc/quaternion.hpp"

#include "Common/Math/Vector3.h"
#include "PhysicsMaterialProperties.h"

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

    using ColliderShape = std::variant<BoxShape, SphereShape, CapsuleShape>;

    struct CompoundChild
    {
        ColliderShape Shape;
        math::Vector3 Position;
        glm::quat Rotation;

        u64 Id;
        std::optional<u8> Layer;
        std::optional<PhysicsMaterialProperties> Material;

        bool operator==(const CompoundChild& other) const
        {
            return Shape == other.Shape && glm::vec3(Position) == glm::vec3(other.Position) && Rotation == other.Rotation &&
                Id == other.Id && Layer == other.Layer && Material == other.Material;
        }
    };

    struct CompoundShape
    {
        std::vector<CompoundChild> Children;

        bool operator==(const CompoundShape&) const = default;
    };

    using BodyShape = std::variant<BoxShape, SphereShape, CapsuleShape, CompoundShape>;
}
