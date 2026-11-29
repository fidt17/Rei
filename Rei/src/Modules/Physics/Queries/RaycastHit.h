#pragma once

#include "Common/Math/Vector3.h"
#include "Ecs/Entity.h"

namespace rei::physics
{
    struct CastHit
    {
        math::Vector3 Position;
        f32 Distance = 0.0f;
        ecs::Entity Entity = ecs::NULL_ENTITY;
        // Outward unit normal in world coordinates, or zero if there is no surface normal.
        math::Vector3 Normal{};
    };

    using RaycastHit = CastHit;
}
