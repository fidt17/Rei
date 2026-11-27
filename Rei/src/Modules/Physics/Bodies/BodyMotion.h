#pragma once

namespace rei::physics
{
    SERIALIZABLE_ENUM(BodyMotion)
    {
        Static = 0,
        Dynamic = 1,
        Kinematic = 2
    };
}
