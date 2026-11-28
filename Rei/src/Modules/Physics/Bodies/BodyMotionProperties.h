#pragma once

#include <cmath>

#include "Common/Primitives.h"

namespace rei::physics
{
    struct AxisLocks
    {
        bool X = false;
        bool Y = false;
        bool Z = false;

        bool All() const { return X && Y && Z; }
        bool operator==(const AxisLocks&) const = default;
    };

    struct BodyMotionProperties
    {
        static constexpr f32 DEFAULT_GRAVITY_FACTOR = 1.0f;
        static constexpr f32 DEFAULT_DAMPING = 0.05f;

        f32 GravityFactor = DEFAULT_GRAVITY_FACTOR;
        f32 LinearDamping = DEFAULT_DAMPING;
        f32 AngularDamping = DEFAULT_DAMPING;
        bool ContinuousCollisionDetection = false;
        AxisLocks LockPosition;
        AxisLocks LockRotation;

        static bool IsValidDamping(const f32 value) { return std::isfinite(value) && value >= 0.0f; }
        bool IsValid() const
        {
            return std::isfinite(GravityFactor) && IsValidDamping(LinearDamping) && IsValidDamping(AngularDamping) &&
                !(LockPosition.All() && LockRotation.All());
        }

        bool operator==(const BodyMotionProperties&) const = default;
    };
}
