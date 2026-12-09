#include "pch.h"
#include "ShadowCasterContour.h"
#include "Common/Math/Bounds.h"
#include <algorithm>
#include <cmath>

namespace
{
    f64 Turn(const glm::vec2& a, const glm::vec2& b, const glm::vec2& c)
    {
        const auto ab = glm::dvec2(b) - glm::dvec2(a);
        const auto ac = glm::dvec2(c) - glm::dvec2(a);
        return ab.x * ac.y - ab.y * ac.x;
    }

    bool IsOutside(const rei::math::Bounds& bounds, const glm::mat4& localToClip, const glm::vec2& normal, const f32 offset)
    {
        const auto nx = normal.x * localToClip[0][0] + normal.y * localToClip[0][1];
        const auto ny = normal.x * localToClip[1][0] + normal.y * localToClip[1][1];
        const auto nz = normal.x * localToClip[2][0] + normal.y * localToClip[2][1];
        const auto d = normal.x * localToClip[3][0] + normal.y * localToClip[3][1] + offset;
        const auto furthest = nx * (nx >= 0 ? bounds.Max.x : bounds.Min.x)
            + ny * (ny >= 0 ? bounds.Max.y : bounds.Min.y)
            + nz * (nz >= 0 ? bounds.Max.z : bounds.Min.z) + d;
        if (!(furthest < 0.0f)) return false;

        // Account for cancellation when converting the edge plane to local space.
        const auto magnitude = [&](const u32 column)
        {
            return std::abs(normal.x * localToClip[column][0]) + std::abs(normal.y * localToClip[column][1]);
        };
        const auto errorScale = magnitude(0) * (std::max)(std::abs(bounds.Min.x), std::abs(bounds.Max.x))
            + magnitude(1) * (std::max)(std::abs(bounds.Min.y), std::abs(bounds.Max.y))
            + magnitude(2) * (std::max)(std::abs(bounds.Min.z), std::abs(bounds.Max.z))
            + magnitude(3) + std::abs(offset);
        return furthest < -(std::max)(1.0f, errorScale) * (8.0f * std::numeric_limits<f32>::epsilon());
    }
}

rei::render::ShadowCasterContour rei::render::ShadowCasterContour::FromClipPoints(ClipPoints points, const f32 padding)
{
    if (!std::ranges::all_of(points, [](const auto& point) { return std::isfinite(point.x) && std::isfinite(point.y); }))
        return {};

    std::ranges::sort(points, [](const auto& a, const auto& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    const auto uniqueEnd = std::unique(points.begin(), points.end());
    if (uniqueEnd - points.begin() < 3) return {};

    // Andrew's monotone chain, keeping only the outer turns of the two chains.
    std::array<glm::vec2, 2 * ClipPoints{}.size()> hull;
    size_t count = 0;
    const auto append = [&](const glm::vec2& point, const size_t start)
    {
        while (count >= start + 2 && Turn(hull[count - 2], hull[count - 1], point) <= 0.0) --count;
        hull[count++] = point;
    };
    for (auto point = points.begin(); point != uniqueEnd; ++point) append(*point, 0);
    const auto upperStart = count - 1;
    for (auto point = uniqueEnd - 1; point != points.begin(); --point) append(*(point - 1), upperStart);
    --count;
    if (count < 3) return {};

    ShadowCasterContour contour;
    for (size_t i = 0; i < count; ++i)
    {
        const auto& start = hull[i];
        const auto delta = hull[(i + 1) % count] - start;
        const auto length = std::abs(delta.x) + std::abs(delta.y);
        if (length <= std::numeric_limits<f32>::epsilon()) continue;

        // L1 normalization makes padding a square in clip space, matching the PCF footprint.
        const glm::vec2 normal(-delta.y / length, delta.x / length);
        const auto offset = -glm::dot(normal, start) + padding;
        contour._edges[contour._edgeCount++] = {normal, offset};
    }
    return contour;
}

bool rei::render::ShadowCasterContour::Intersects(const math::Bounds& localBounds, const glm::mat4& localToLightClip) const
{
    if (!localBounds.IsValid()) return true;
    for (size_t i = 0; i < _edgeCount; ++i)
    {
        const auto& edge = _edges[i];
        if (IsOutside(localBounds, localToLightClip, edge.InwardNormal, edge.Offset)) return false;
    }
    return true;
}
