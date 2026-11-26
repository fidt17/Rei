#pragma once

#include "Common/Math/Vector3.h"
#include "Common/Primitives.h"

namespace rei::physics
{
    struct PhysicsSettings
    {
        static constexpr u32 MAX_PROJECT_BODIES = 1'048'576;

        u32 MaxBodies = 1024;
        u32 ObjectLayerCount = 256;
        math::Vector3 Gravity{0, -9.81f, 0};
        u32 StepsPerSecond = 60;
        u32 MaxStepsPerFrame = 4;
    };
}
