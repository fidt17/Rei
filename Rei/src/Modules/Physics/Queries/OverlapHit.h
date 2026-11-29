#pragma once

#include "Ecs/Entity.h"

namespace rei::physics
{
    struct OverlapHit
    {
        ecs::Entity Entity = ecs::NULL_ENTITY;
    };
}
