#pragma once

#include "Core.h"

namespace rei::physics
{
    class PhysicsMaterial
    {
        DATA_ASSET_BODY(PhysicsMaterial)

        SERIALIZE f32 _friction = 0.2f;
        REI_RANGE(0.0f, 1.0f)
        SERIALIZE f32 _bounciness = 0.0f;

    public:
        f32 GetFriction() const { return _friction; }
        f32 GetBounciness() const { return _bounciness; }
    };
}
