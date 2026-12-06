#pragma once
#include "Bounds.h"
#include "glm/gtc/type_ptr.hpp"

namespace rei::math
{
    namespace clip_volume
    {
        inline bool IsBeyondPlane(const Bounds& bounds, const f32* clip, const u32 axis, const f32 sign)
        {
            const f32 nx = clip[3] + sign * clip[axis];
            const f32 ny = clip[7] + sign * clip[4 + axis];
            const f32 nz = clip[11] + sign * clip[8 + axis];
            const f32 offset = clip[15] + sign * clip[12 + axis];
            const auto furthest = nx * (nx >= 0 ? bounds.Max.x : bounds.Min.x)
                + ny * (ny >= 0 ? bounds.Max.y : bounds.Min.y)
                + nz * (nz >= 0 ? bounds.Max.z : bounds.Min.z) + offset;
            if (!(furthest < 0)) return false;

            // Bound roundoff in both clip coordinates, even when their difference is small.
            const auto magnitude = (std::abs(clip[3]) + std::abs(clip[axis])) * (std::max)(std::abs(bounds.Min.x), std::abs(bounds.Max.x))
                + (std::abs(clip[7]) + std::abs(clip[4 + axis])) * (std::max)(std::abs(bounds.Min.y), std::abs(bounds.Max.y))
                + (std::abs(clip[11]) + std::abs(clip[8 + axis])) * (std::max)(std::abs(bounds.Min.z), std::abs(bounds.Max.z))
                + std::abs(clip[15]) + std::abs(clip[12 + axis]);
            const auto padding = (std::max)(1.0f, magnitude) * (8 * std::numeric_limits<f32>::epsilon());
            return furthest < -padding;
        }
    }

    inline bool IntersectsClipVolume(const Bounds& bounds, const glm::mat4& localToClip)
    {
        if (!bounds.IsValid()) return true;
        const auto clip = glm::value_ptr(localToClip);
        // OpenGL clips against w +/- x, y, z before dividing by w.
        for (const u32 axis : {2u, 0u, 1u})
        {
            if (clip_volume::IsBeyondPlane(bounds, clip, axis, -1.0f) ||
                clip_volume::IsBeyondPlane(bounds, clip, axis, 1.0f)) return false;
        }
        return true;
    }
}
