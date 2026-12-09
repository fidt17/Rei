#include "pch.h"
#include "SpotLightDepthMap.h"
#include "glm/gtc/matrix_transform.hpp"
#include <algorithm>

i32 rei::render::SpotLightDepthMap::FindLayer(const ecs::Entity light) const
{
    for (i32 layer = 0; layer < _layerCount; ++layer)
    {
        if (_projections[layer].Light == light) return layer;
    }
    return -1;
}

void rei::render::SpotLightDepthMap::UpdateProjections(std::span<const LightSnapshot::SpotLightData> lights, const i32 limit, const bool requireShadowCaster)
{
    _layerCount = 0;
    if (limit == 0) return;
    for (const auto& light : lights)
    {
        if (light.Range <= NEAR_CLIP || light.OuterAngle <= 0) continue;
        if (requireShadowCaster && (!light.CastShadows || light.Strength <= 0)) continue;

        const auto position = glm::vec3(light.Position);
        const auto direction = glm::vec3(light.Direction);
        const auto view = glm::lookAt(position, position + direction, glm::vec3(light.Up));
        const auto projection = glm::perspective(glm::radians(light.OuterAngle), 1.0f, NEAR_CLIP, light.Range);
        _projections[_layerCount++] = {light.Entity, projection * view, light.Range, 1.0f / projection[0][0]};
        if (_layerCount == limit) break;
    }
}

bool rei::render::SpotLightDepthMap::Render(std::span<const LightSnapshot::SpotLightData> lights, const RendererSettings::SpotShadows& settings, const std::span<const ShadowCaster> casters)
{
    REI_PROFILE_SCOPE(profiling::markers::SPOT_SHADOWS.Id, _gpuShadows);

    return Render(lights, settings.Resolution, std::clamp(settings.MaxCasters, 0, MAX_LIGHTS), true, casters);
}

bool rei::render::SpotLightDepthMap::RenderPreview(std::span<const LightSnapshot::SpotLightData> lights, const i32 resolution, const std::span<const ShadowCaster> casters)
{
    return Render(lights, resolution, 1, false, casters);
}

bool rei::render::SpotLightDepthMap::Render(std::span<const LightSnapshot::SpotLightData> lights, const i32 resolution, const i32 limit, const bool requireShadowCaster, const std::span<const ShadowCaster> casters)
{
    UpdateProjections(lights, limit, requireShadowCaster);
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
