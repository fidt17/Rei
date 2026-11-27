#pragma once

#include "Common/Math/Vector3.h"
#include "Ecs/Entity.h"
#include "Modules/Physics/Bodies/BodyHandle.h"

namespace rei::physics
{
    struct RaycastHit
    {
        BodyHandle Body;
        math::Vector3 Position;
        f32 Distance = 0.0f;
        ecs::Entity Entity = ecs::NULL_ENTITY; // Bodies created directly through PhysicsService have no entity.
        // Unit outward normal in world coordinates. A zero-distance hit has a zero normal.
        math::Vector3 Normal{};
    };
}
