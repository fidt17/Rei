#pragma once

#include "Common/Primitives.h"

namespace rei::physics
{
    struct PhysicsMaterialProperties
    {
        f32 Friction = 0.2f;
        f32 Bounciness = 0.0f;

        bool operator==(const PhysicsMaterialProperties&) const = default;
    };
}
