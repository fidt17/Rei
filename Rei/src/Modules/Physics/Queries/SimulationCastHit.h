#pragma once

#include "Common/Math/Vector3.h"
#include "Ecs/Entity.h"
#include "Modules/Physics/Bodies/BodyHandle.h"

namespace rei::physics::internal
{
    struct SimulationCastHit
    {
        BodyHandle Body;
        math::Vector3 Position;
        f32 Distance = 0.0f;
        ecs::Entity Entity = ecs::NULL_ENTITY;
        // Outward unit normal in world coordinates, or zero if there is no surface normal.
        math::Vector3 Normal{};
    };
}
