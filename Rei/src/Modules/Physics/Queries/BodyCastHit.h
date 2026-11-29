#pragma once

#include "SimulationCastHit.h"

namespace rei::physics::internal
{
    struct BodyCastHit
    {
        SimulationCastHit Hit;
        u64 ShapeId = 0;
    };
}
