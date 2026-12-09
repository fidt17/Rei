#include "pch.h"
#include "SpotLightDepthMap.h"
#include "glm/gtc/matrix_transform.hpp"
#include <algorithm>

namespace
{
    bool IntersectsCamera(const glm::mat4& worldToCameraClip, const glm::mat4& lightView,
        const glm::vec3& position, const f32 range, const f32 coneSlope)
    {
        // Light-view space looks down -Z. The radial range also bounds the cone's width.
        const auto radius = std::min(range, range * coneSlope);
        rei::math::Bounds bounds;
        bounds.Include({-radius, -radius, -range});
        bounds.Include({radius, radius, 0});

        glm::mat4 lightToWorld(glm::transpose(glm::mat3(lightView)));
        lightToWorld[3] = glm::vec4(position, 1);
        return rei::math::IntersectsClipVolume(bounds, worldToCameraClip * lightToWorld);
    }
}

i32 rei::render::SpotLightDepthMap::FindLayer(const ecs::Entity light) const
{
    for (i32 layer = 0; layer < _layerCount; ++layer)
    {
        if (_projections[layer].Light == light) return layer;
    }
    return -1;
}

void rei::render::SpotLightDepthMap::UpdateProjections(std::span<const LightSnapshot::SpotLightData> lights, const i32 limit, const std::optional<glm::mat4>& worldToCameraClip)
{
    _layerCount = 0;
    if (limit == 0) return;
    u64 culled = 0;
    for (const auto& light : lights)
    {
        if (light.Range <= NEAR_CLIP || light.OuterAngle <= 0) continue;
        if (worldToCameraClip && (!light.CastShadows || light.Strength <= 0)) continue;

        const auto position = glm::vec3(light.Position);
        const auto direction = glm::vec3(light.Direction);
        const auto view = glm::lookAt(position, position + direction, glm::vec3(light.Up));
        const auto projection = glm::perspective(glm::radians(light.OuterAngle), 1.0f, NEAR_CLIP, light.Range);
        const auto coneSlope = 1.0f / projection[0][0];
        if (worldToCameraClip && !IntersectsCamera(*worldToCameraClip, view, position, light.Range, coneSlope))
        {
            ++culled;
            continue;
        }
        _projections[_layerCount++] = {light.Entity, projection * view, light.Range, coneSlope};
        if (_layerCount == limit) break;
    }
    if (culled != 0) profiling::Count(profiling::markers::SPOT_SHADOW_CULLED_LIGHTS.Id, culled);
}

bool rei::render::SpotLightDepthMap::Render(std::span<const LightSnapshot::SpotLightData> lights, const glm::mat4& worldToCameraClip,
    const RendererSettings::SpotShadows& settings, const std::span<const ShadowCaster> casters)
{
    REI_PROFILE_SCOPE(profiling::markers::SPOT_SHADOWS.Id, _gpuShadows);

    UpdateProjections(lights, std::clamp(settings.MaxCasters, 0, MAX_LIGHTS), worldToCameraClip);
    if (!RenderDepth(settings.Resolution, casters)) return false;
    profiling::Count(profiling::markers::SPOT_SHADOW_MAPS.Id, _layerCount);
    return true;
}

bool rei::render::SpotLightDepthMap::RenderPreview(std::span<const LightSnapshot::SpotLightData> lights, const i32 resolution, const std::span<const ShadowCaster> casters)
{
    // Preview shows the first projectable light even when its beam is outside the camera.
    UpdateProjections(lights, 1, std::nullopt);
    return RenderDepth(resolution, casters);
}

bool rei::render::SpotLightDepthMap::RenderDepth(const i32 resolution, const std::span<const ShadowCaster> casters)
{
    if (_layerCount == 0) return false;
    _depthPass.SetResolution(resolution);
    std::array<ShadowProjection, MAX_LIGHTS> layers;
    for (i32 layer = 0; layer < _layerCount; ++layer)
        layers[layer].WorldToLightClip = _projections[layer].WorldToLightClip;
    return _depthPass.Render({layers.data(), static_cast<size_t>(_layerCount)}, casters, {}, profiling::markers::SPOT_SHADOW_MESH_DRAWS.Id);
}

void rei::render::SpotLightDepthMap::Dispose()
{
    _depthPass.Dispose();
    _gpuShadows.Dispose();
}
