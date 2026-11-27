#pragma once

#include "Modules/Physics/Bodies/BodyHandle.h"
#include "Ecs/Entity.h"

namespace rei::physics
{
    struct OverlapHit
    {
        BodyHandle Body;
        ecs::Entity Entity = ecs::NULL_ENTITY;
    };
}
