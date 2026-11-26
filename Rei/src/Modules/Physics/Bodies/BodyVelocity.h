#pragma once

#include "Common/Math/Vector3.h"

namespace rei::physics
{
    struct BodyVelocity
    {
        math::Vector3 Linear{};
        math::Vector3 Angular{};
    };
}
