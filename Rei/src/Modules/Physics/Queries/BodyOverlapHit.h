#pragma once

#include "Modules/Physics/Bodies/BodyHandle.h"

namespace rei::physics::internal
{
    struct BodyOverlapHit
    {
        BodyHandle Body;
        u64 ShapeId = 0;

        bool operator==(const BodyOverlapHit&) const = default;
    };
}
