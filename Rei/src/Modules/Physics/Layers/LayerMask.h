#pragma once

#include "Common/Primitives.h"

namespace rei::physics
{
    class PhysicsService;

    class LayerMask
    {
    public:
        constexpr LayerMask() = default;

    private:
        friend class PhysicsService;
        explicit constexpr LayerMask(u32 bits) : _bits(bits) {}

        u32 _bits = 0;
    };
}
