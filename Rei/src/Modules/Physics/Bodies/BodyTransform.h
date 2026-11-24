#pragma once

#include "Common/Math/Vector3.h"
#include "glm/gtc/quaternion.hpp"

namespace rei::physics
{
    // Position and rotation in world space. Shape dimensions are set separately.
    struct BodyTransform
    {
        math::Vector3 Position{};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
    };
}
