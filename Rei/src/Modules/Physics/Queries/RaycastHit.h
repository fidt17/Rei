#pragma once

#include "Common/Math/Vector3.h"
#include "Modules/Physics/Bodies/BodyHandle.h"

namespace rei::physics
{
    struct RaycastHit
    {
        BodyHandle Body;
        math::Vector3 Position;
        f32 Distance = 0.0f;
    };
}
