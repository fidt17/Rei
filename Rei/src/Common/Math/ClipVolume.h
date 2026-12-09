#pragma once
#include "Bounds.h"
#include "glm/gtc/type_ptr.hpp"

namespace rei::math
{
    enum class ClipNearPlane { Test, Ignore };

    struct ClipRectangle
    {
        glm::vec2 Min{-1.0f};
        glm::vec2 Max{1.0f};
    };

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

        inline bool IntersectsOrthographic(const Bounds& bounds, const f32* clip, const ClipNearPlane nearPlane, const ClipRectangle& rectangle)
        {
            for (u32 axis = 0; axis < 3; ++axis)
            {
                const auto x = clip[axis];
                const auto y = clip[4 + axis];
                const auto z = clip[8 + axis];
                const auto offset = clip[12 + axis];
                const auto low = x * (x < 0 ? bounds.Max.x : bounds.Min.x)
                    + y * (y < 0 ? bounds.Max.y : bounds.Min.y)
                    + z * (z < 0 ? bounds.Max.z : bounds.Min.z) + offset;
                const auto high = x * (x < 0 ? bounds.Min.x : bounds.Max.x)
                    + y * (y < 0 ? bounds.Min.y : bounds.Max.y)
                    + z * (z < 0 ? bounds.Min.z : bounds.Max.z) + offset;
                const bool testLowerPlane = axis != 2 || nearPlane == ClipNearPlane::Test;
                const auto min = axis == 2 ? -1.0f : rectangle.Min[axis];
                const auto max = axis == 2 ? 1.0f : rectangle.Max[axis];
                if (!((testLowerPlane && high < min) || low > max)) continue;

                const auto magnitude = std::abs(x) * (std::max)(std::abs(bounds.Min.x), std::abs(bounds.Max.x))
                    + std::abs(y) * (std::max)(std::abs(bounds.Min.y), std::abs(bounds.Max.y))
                    + std::abs(z) * (std::max)(std::abs(bounds.Min.z), std::abs(bounds.Max.z))
                    + std::abs(offset) + 1.0f;
                const auto padding = magnitude * (8 * std::numeric_limits<f32>::epsilon());
                if ((testLowerPlane && high < min - padding) || low > max + padding) return false;
            }
            return true;
        }
    }

    inline bool IntersectsClipVolume(const Bounds& bounds, const glm::mat4& localToClip,
        const ClipNearPlane nearPlane = ClipNearPlane::Test, const ClipRectangle& orthographicRectangle = {})
    {
        if (!bounds.IsValid()) return true;
        const auto clip = glm::value_ptr(localToClip);
        // With constant w = 1, one interval test covers both planes on an axis.
        if (clip[3] == 0 && clip[7] == 0 && clip[11] == 0 && clip[15] == 1)
            return clip_volume::IntersectsOrthographic(bounds, clip, nearPlane, orthographicRectangle);

        // OpenGL clips against w +/- x, y, z before dividing by w.
        for (const u32 axis : {2u, 0u, 1u})
        {
            if (clip_volume::IsBeyondPlane(bounds, clip, axis, -1.0f)) return false;
            if ((axis != 2 || nearPlane == ClipNearPlane::Test) && clip_volume::IsBeyondPlane(bounds, clip, axis, 1.0f)) return false;
        }
        return true;
    }
}
