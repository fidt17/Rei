#pragma once

#include "Common/Primitives.h"

namespace rei::physics
{
    struct PhysicsSettings
    {
        u32 MaxBodies = 1024;
        u32 ObjectLayerCount = 256;
    };
}
