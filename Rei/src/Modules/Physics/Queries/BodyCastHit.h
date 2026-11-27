#pragma once

#include "RaycastHit.h"

namespace rei::physics::internal
{
    struct BodyCastHit
    {
        CastHit Hit;
        u64 ShapeId = 0;
    };
}
