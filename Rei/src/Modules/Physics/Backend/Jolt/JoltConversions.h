#pragma once

#include "Common/Math/Ray.h"
#include "glm/gtc/quaternion.hpp"

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>
#include <Jolt/Physics/Collision/RayCast.h>

namespace rei::physics::internal
{
    inline JPH::Vec3 ToJoltVector(const math::Vector3& vector)
    {
        return {vector.x, vector.y, vector.z};
    }

    inline JPH::RVec3 ToJoltPosition(const math::Vector3& position)
    {
        return {position.x, position.y, position.z};
    }

    inline JPH::Quat ToJoltRotation(const glm::quat& rotation)
    {
        return {rotation.x, rotation.y, rotation.z, rotation.w};
    }

    inline JPH::RRayCast ToJoltRay(const math::Ray& ray, const f32 maxDistance)
    {
        const auto& direction = ray.Direction;
        return {ToJoltPosition(ray.Origin), ToJoltVector(direction) * maxDistance};
    }

    inline math::Vector3 FromJoltVector(JPH::Vec3Arg vector)
    {
        return {vector.GetX(), vector.GetY(), vector.GetZ()};
    }

    inline glm::quat FromJoltRotation(JPH::QuatArg rotation)
    {
        return {rotation.GetW(), rotation.GetX(), rotation.GetY(), rotation.GetZ()};
    }

    inline math::Vector3 FromJoltPosition(JPH::RVec3Arg position)
    {
        return {static_cast<f32>(position.GetX()), static_cast<f32>(position.GetY()), static_cast<f32>(position.GetZ())};
    }
}
