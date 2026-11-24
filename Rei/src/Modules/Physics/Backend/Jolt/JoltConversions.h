#pragma once

#include "Common/Math/Vector3.h"
#include "glm/gtc/quaternion.hpp"

#ifdef REI_USE_JOLT_CONFIG_HEADER
#include "ReiJoltConfig.h"
#endif
#include <Jolt/Jolt.h>
#include <Jolt/Math/Quat.h>
#include <Jolt/Math/Real.h>

namespace rei::physics::internal
{
    inline JPH::RVec3 ToJoltPosition(const math::Vector3& position)
    {
        return {position.x, position.y, position.z};
    }

    inline JPH::Quat ToJoltRotation(const glm::quat& rotation)
    {
        return {rotation.x, rotation.y, rotation.z, rotation.w};
    }
}
