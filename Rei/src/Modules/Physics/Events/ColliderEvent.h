#pragma once

#include "Modules/Physics/Bodies/BodyHandle.h"

namespace rei::physics
{
    enum class ColliderEventKind
    {
        Trigger,
        Collision
    };

    struct ColliderEvent
    {
        BodyHandle First;
        BodyHandle Second;
        bool Entered;
        ColliderEventKind Kind;
        u64 FirstShape = 0;
        u64 SecondShape = 0;
    };
}
