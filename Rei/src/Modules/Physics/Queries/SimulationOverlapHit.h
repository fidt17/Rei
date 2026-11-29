#pragma once

#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Ecs/Entity.h"

namespace rei::physics::internal
{
    struct SimulationOverlapHit
    {
        BodyHandle Body;
        ecs::Entity Entity = ecs::NULL_ENTITY;
    };
}
