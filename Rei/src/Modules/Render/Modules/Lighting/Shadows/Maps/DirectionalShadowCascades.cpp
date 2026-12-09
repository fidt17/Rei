#include "pch.h"
#include "DirectionalShadowCascades.h"
#include "glm/gtc/matrix_transform.hpp"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr f32 CASTER_PADDING = 40.0f;
    constexpr f32 NEAR_PLANE = 0.1f;
    using PlaneCorners = std::array<glm::vec3, 4>;

    PlaneCorners UnprojectPlane(const glm::mat4& inverseProjection, const f32 clipZ)
    {
        PlaneCorners corners;
        u32 index = 0;
        for (const auto y : {-1.0f, 1.0f})
        {
            for (const auto x : {-1.0f, 1.0f})
            {
                const auto point = inverseProjection * glm::vec4(x, y, clipZ, 1);
                corners[index++] = glm::vec3(point) / point.w;
            }
        }
        return corners;
    }

    using SliceCorners = std::array<glm::vec3, 8>;

    SliceCorners GetSliceCorners(const PlaneCorners& nearCorners, const PlaneCorners& farCorners, const f32 start, const f32 end)
    {
        SliceCorners result;
        for (u32 i = 0; i < nearCorners.size(); ++i)
        {
            result[i] = glm::mix(nearCorners[i], farCorners[i], start);
            result[i + nearCorners.size()] = glm::mix(nearCorners[i], farCorners[i], end);
        }
        return result;
    }

    glm::mat4 BuildStableProjection(const SliceCorners& viewCorners, const glm::mat4& viewToLight, const i32 resolution)
    {
        glm::vec3 center(0);
        for (const auto& corner : viewCorners) center += corner;
        center /= static_cast<f32>(viewCorners.size());

        f32 radius = 0;
        for (const auto& corner : viewCorners) radius = std::max(radius, glm::distance(corner, center));
        const auto extent = std::ceil(radius * 16.0f) / 16.0f + 2.0f * radius / resolution;
        const auto texel = 2.0f * extent / resolution;
        auto lightCenter = glm::vec3(viewToLight * glm::vec4(center, 1));
        lightCenter.x = std::round(lightCenter.x / texel) * texel;
        lightCenter.y = std::round(lightCenter.y / texel) * texel;
        const auto offset = -lightCenter - glm::vec3(0, 0, extent + CASTER_PADDING + NEAR_PLANE);
        const auto projection = glm::ortho(-extent, extent, -extent, extent, NEAR_PLANE, 2 * extent + CASTER_PADDING + NEAR_PLANE);
        return projection * glm::translate(glm::mat4(1), offset);
    }

    rei::render::ShadowProjection BuildCascadeProjection(const SliceCorners& corners, const glm::mat4& worldToLight,
        const glm::mat4& viewToLight, const i32 resolution)
    {
        const auto lightToClip = BuildStableProjection(corners, viewToLight, resolution);
        const auto viewToLightClip = lightToClip * viewToLight;
        rei::render::ShadowCasterContour::ClipPoints points;
        for (size_t i = 0; i < points.size(); ++i)
            points[i] = glm::vec2(viewToLightClip * glm::vec4(corners[i], 1));

        rei::math::ClipRectangle bounds{points.front(), points.front()};
        for (const auto& point : points)
        {
            bounds.Min = glm::min(bounds.Min, point);
            bounds.Max = glm::max(bounds.Max, point);
        }

        // Leave two texels for the 3x3 PCF filter and bilinear taps.
        constexpr f32 filterPaddingTexels = 2.0f;
        const auto padding = 2.0f * filterPaddingTexels / resolution;
        return {lightToClip * worldToLight,
            {glm::max(bounds.Min - padding, glm::vec2(-1)), glm::min(bounds.Max + padding, glm::vec2(1))},
            rei::render::ShadowCasterContour::FromClipPoints(points, padding)};
    }
}

bool rei::render::BuildDirectionalShadowCascades(const glm::vec3& lightDirection, const glm::mat4& cameraView, const glm::mat4& cameraProjection,
    const RendererSettings::DirectionalShadows& settings, DirectionalShadowCascades& cascades)
{
    const auto inverseProjection = glm::inverse(cameraProjection);
    const auto nearCorners = UnprojectPlane(inverseProjection, -1.0f);
    const auto farCorners = UnprojectPlane(inverseProjection, 1.0f);
    const auto nearDepth = -nearCorners.front().z;
    const auto farDepth = -farCorners.front().z;
    const auto range = std::min(farDepth, settings.Distance) - nearDepth;
    if (!(range > 0) || !std::isfinite(range) || !std::isfinite(farDepth)) return false;

    const auto count = settings.Count;
    const auto up = std::abs(lightDirection.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const auto worldToLight = glm::lookAt(glm::vec3(0), lightDirection, up);
    const auto viewToLight = worldToLight * glm::inverse(cameraView);
    const auto depthSpan = farDepth - nearDepth;
    f32 previousEnd = 0;
    f32 previousBlendStart = 0;
    for (i32 cascade = 0; cascade < count; ++cascade)
    {
        const auto end = range * settings.Splits[cascade];
        const auto blendWidth = cascade + 1 < count
            ? (end - previousEnd) * settings.BlendFraction
            : range * settings.FadeFraction;
        const auto blendStart = end - blendWidth;
        // The next map must already cover receivers in this slice's blend strip.
        const auto corners = GetSliceCorners(nearCorners, farCorners, previousBlendStart / depthSpan, end / depthSpan);
        cascades.Projections[cascade] = BuildCascadeProjection(corners, worldToLight, viewToLight, settings.Resolution);
        cascades.Depths[cascade] = {nearDepth + end, nearDepth + blendStart};
        previousEnd = end;
        previousBlendStart = blendStart;
    }
    return true;
}
