#include "pch.h"
#include "SpotLightDepthMap.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/Modules/Lighting/LightUtility.h"
#include "rei_behaviours/render/light/SpotLight.h"

i32 rei::render::SpotLightDepthMap::FindLayer(const ecs::Entity light) const
{
    for (i32 layer = 0; layer < _layerCount; ++layer)
    {
        if (_projections[layer].Light == light) return layer;
    }
    return -1;
}

void rei::render::SpotLightDepthMap::UpdateProjections(const i32 limit, const bool requireShadowCaster)
{
    _layerCount = 0;
    if (limit == 0) return;
    ECS_WORLD(GetInternalWorld());
    const auto lights = FILTER(SpotLight, ActiveTag);
    FOR(e, lights)
    {
        const auto& light = GET(e, SpotLight);
        if (!light.IsEnabled() || light.GetRange() <= NEAR_CLIP || light.GetOuterAngle() <= 0) continue;
        if (requireShadowCaster && (!light.GetCastShadows() || light.GetStrength() <= 0)) continue;

        const auto position = glm::vec3(light.GetTransform().GetWorldPosition());
        const auto rotation = light_utility::WorldRotation(light.GetTransform());
        const auto forward = rotation * glm::vec3(0, 0, 1);
        const auto up = rotation * glm::vec3(0, 1, 0);
        const auto range = light.GetRange();
        const auto projection = glm::perspective(glm::radians(light.GetOuterAngle()), 1.0f, NEAR_CLIP, range);
        _projections[_layerCount++] = {e, projection * glm::lookAt(position, position + forward, up), range, 1.0f / projection[0][0]};
        if (_layerCount == limit) break;
    }
}

bool rei::render::SpotLightDepthMap::Render(const RendererSettings::SpotShadows& settings, const bool requireShadowCaster)
{
    UpdateProjections(requireShadowCaster ? settings.MaxCasters : 1, requireShadowCaster);
    if (_layerCount == 0) return false;
    _depthPass.SetResolution(settings.Resolution);
    std::array<glm::mat4, MAX_LIGHTS> matrices;
    for (i32 layer = 0; layer < _layerCount; ++layer)
        matrices[layer] = _projections[layer].WorldToLightClip;
    return _depthPass.Render({matrices.data(), static_cast<size_t>(_layerCount)});
}
