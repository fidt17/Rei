#pragma once

#include "Common/Primitives.h"

namespace rei::physics
{
    // Identifies a body during the current engine session.
    struct BodyHandle
    {
        u64 BodyId = 0;

        bool operator==(const BodyHandle&) const = default;
    };
}
