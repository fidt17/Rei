#pragma once

#include "Common/Primitives.h"

namespace rei::render
{
    struct GeometrySortingRange
    {
        i32 Min;
        i32 Max;

        bool Contains(i32 order) const { return order >= Min && order <= Max; }
    };
}
