#pragma once

#include "BodyTransform.h"

namespace rei::physics
{
    struct StaticBoxSettings
    {
        BodyTransform Transform{};
        // Distance from the box center to each face along its local axes.
        math::Vector3 HalfExtents{};
        u8 Layer = 0;
    };
}
