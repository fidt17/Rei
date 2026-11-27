#pragma once

#include <optional>

#include "RaycastHit.h"

namespace rei::physics::internal
{
    struct BodyCastHit
    {
        CastHit Hit;
        std::optional<u32> SubShapeIndex;
    };
}
