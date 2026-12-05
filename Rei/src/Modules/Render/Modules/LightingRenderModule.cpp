#include "pch.h"
#include "LightingRenderModule.h"
#include "Modules/Render/Lighting/Frame/LightCollector.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/Lighting/Shadows/DirectionalLightDepthMap.h"
#include "Modules/Render/Lighting/Shadows/SpotLightDepthMap.h"


rei::render::LightingRenderModule::LightingRenderModule(const std::shared_ptr<CameraModule>& cameraModule): _cameraModule(cameraModule)
{
}

void rei::render::LightingRenderModule::OnBeforeRender()
{
    LightCollector::Collect(_cameraModule->GetCamera(), _snapshot);
    _selector.BeginFrame();
}

void rei::render::LightingRenderModule::RenderShadows(DirectionalLightDepthMap& directionalMap, SpotLightDepthMap& spotMap)
{
    const auto& directional = _snapshot.Directional;
    if (directional.CastShadows && directionalMap.Render(directional.Direction, _cameraModule->GetViewMatrix(),
        _cameraModule->GetProjectionMatrix(), _snapshot.Settings.DirectionalShadows))
    {
        _directionalShadowMap = &directionalMap;
        directionalMap.GetDepthPass().Bind(Shader::GetDirectionalShadowTextureUnit());
    }

    const bool hasSpotLights = _snapshot.Settings.SpotLightLimit > 0 && !_snapshot.SpotLights.empty();
    if (hasSpotLights && spotMap.Render(_snapshot.Settings.SpotShadows, true))
    {
        _spotShadowMap = &spotMap;
        spotMap.GetDepthPass().Bind(Shader::GetSpotShadowTextureUnit());
    }
}

void rei::render::LightingRenderModule::OnAfterRender()
{
    if (_spotShadowMap) _spotShadowMap->GetDepthPass().Unbind();
    if (_directionalShadowMap) _directionalShadowMap->GetDepthPass().Unbind();
    _spotShadowMap = nullptr;
    _directionalShadowMap = nullptr;
    _lightLocations.clear();
    _shadowProjectionPrograms.clear();
    _directionalProjectionPrograms.clear();
    _selector.EndFrame();
}

void rei::render::LightingRenderModule::SetDirectionalValues(const Shader& shader, const LightLocations& locations) const
{
    if (locations[DIRECTIONAL_STRENGTH_SLOT] < 0) return;

    const auto& light = _snapshot.Directional;
    const auto direction = glm::vec3(_cameraModule->GetViewMatrix() * glm::vec4(static_cast<glm::vec3>(light.Direction), 0));
    shader.SetFloat(locations[DIRECTIONAL_STRENGTH_SLOT], light.Strength);
    shader.SetLinearColor(locations[DIRECTIONAL_COLOR_SLOT], light.LinearColor);
    shader.SetVector3(locations[DIRECTIONAL_DIRECTION_SLOT], direction);
    const auto& camera = _cameraModule->GetCamera();
    const auto debug = !camera.IsNull() && camera.Get().GetRenderMode() == DirectionalShadowCascades;
    shader.SetInt(locations[DIRECTIONAL_CASCADE_DEBUG_SLOT], debug);
    const auto count = _directionalShadowMap ? _directionalShadowMap->GetCascadeCount() : 0;
    shader.SetInt(locations[DIRECTIONAL_CASCADE_COUNT_SLOT], count);
    if (_directionalShadowMap && locations[DIRECTIONAL_CASCADE_START_SLOT] >= 0
        && _directionalProjectionPrograms.insert(shader.GetProgramRevision()).second)
    {
        for (i32 cascade = 0; cascade < count; ++cascade)
        {
            const auto slot = DIRECTIONAL_CASCADE_START_SLOT + FIELDS_PER_DIRECTIONAL_CASCADE * cascade;
            shader.SetMatrix4f(locations[slot], _directionalShadowMap->GetWorldToLightClip(cascade));
            shader.SetFloat(locations[slot + 1], _directionalShadowMap->GetCascadeFarDepth(cascade));
            shader.SetFloat(locations[slot + 2], _directionalShadowMap->GetCascadeBlendStart(cascade));
        }
    }
}

void rei::render::LightingRenderModule::SetLightValues(const Shader& shader, const math::Bounds& localBounds, const glm::mat4& modelMatrix, const ecs::Entity object) const
{
    REI_PROFILE_SCOPE(profiling::markers::LIGHTING_APPLY.Id);
    profiling::UniformPhaseScope phase(profiling::UniformPhase::Lighting);
    const auto& locations = GetLightLocations(shader);
    Shader::UniformBatch uniforms(shader, false, Shader::UniformBatch::UploadPolicy::Changed);
    shader.SetFloat(locations[0], _snapshot.Ambient.Strength);
    shader.SetLinearColor(locations[1], _snapshot.Ambient.LinearColor);
    SetDirectionalValues(shader, locations);
    // Fixed-count/custom shaders can use light slots without _PointLightsCount.
    if (std::none_of(locations.begin() + 2, locations.begin() + DIRECTIONAL_STRENGTH_SLOT, [](const i32 location) { return location >= 0; })) return;
    const auto& selected = _selector.Select(localBounds, modelMatrix, object, _snapshot);
    profiling::Count(profiling::markers::LIGHTING_OBJECTS.Id);
    SetPointValues(shader, locations, selected);
    if (std::none_of(locations.begin() + SPOT_START_SLOT, locations.begin() + DIRECTIONAL_STRENGTH_SLOT, [](const i32 location) { return location >= 0; })) return;
    SetSpotValues(shader, locations, _selector.SelectSpots(localBounds, modelMatrix, object, _snapshot));
}

void rei::render::LightingRenderModule::SetPointValues(const Shader& shader, const LightLocations& locations, const LightSelector::Selection& selected) const
{
    profiling::Count(profiling::markers::LIGHTING_SELECTED.Id, selected.Count);
    const LightSnapshot::PointLightData empty{};
    for (i32 i = 0; i < REI_MAX_POINT_LIGHTS_COUNT; ++i)
    {
        const auto& light = i < selected.Count ? _snapshot.PointLights[selected.Indices[i]] : empty;
        const auto slot = 2 + i * 4;
        shader.SetVector3(locations[slot], light.Position);
        shader.SetFloat(locations[slot + 1], light.Strength);
        shader.SetFloat(locations[slot + 2], light.Range);
        shader.SetLinearColor(locations[slot + 3], light.LinearColor);
    }
    shader.SetInt(locations[POINT_COUNT_SLOT], selected.Count);
}

void rei::render::LightingRenderModule::SetSpotValues(const Shader& shader, const LightLocations& locations, const LightSelector::Selection& spots) const
{
    if (spots.Count == 0 && locations[SPOT_COUNT_SLOT] >= 0)
    {
        shader.SetInt(locations[SPOT_COUNT_SLOT], 0);
        return;
    }
    const LightSnapshot::SpotLightData emptySpot{};
    const auto& view = _cameraModule->GetViewMatrix();
    profiling::Count(profiling::markers::LIGHTING_SELECTED.Id, spots.Count);
    for (i32 i = 0; i < REI_MAX_SPOT_LIGHTS_COUNT; ++i)
    {
        const auto& light = i < spots.Count ? _snapshot.SpotLights[spots.Indices[i]] : emptySpot;
        const auto slot = SPOT_START_SLOT + i * SPOT_FIELDS_PER_LIGHT;
        const auto layer = i < spots.Count && _spotShadowMap ? _spotShadowMap->FindLayer(light.Entity) : -1;
        shader.SetInt(locations[slot + 7], layer + 1);
        shader.SetVector3(locations[slot], i < spots.Count ? glm::vec3(view * glm::vec4(static_cast<glm::vec3>(light.Position), 1)) : glm::vec3(0));
        shader.SetFloat(locations[slot + 1], light.Strength);
        shader.SetFloat(locations[slot + 2], light.Range);
        shader.SetLinearColor(locations[slot + 3], light.LinearColor);
        shader.SetVector3(locations[slot + 4], glm::vec3(view * glm::vec4(static_cast<glm::vec3>(light.Direction), 0)));
        shader.SetFloat(locations[slot + 5], light.InnerCosine);
        shader.SetFloat(locations[slot + 6], light.OuterCosine);
    }
    shader.SetInt(locations[SPOT_COUNT_SLOT], spots.Count);
    if (locations[SHADOW_COUNT_SLOT] >= 0 && shader.GetLocation("_SpotShadowDepth") >= 0
        && _shadowProjectionPrograms.insert(shader.GetProgramRevision()).second)
    {
        const auto shadowCount = _spotShadowMap ? _spotShadowMap->GetLayerCount() : 0;
        shader.SetInt(locations[SHADOW_COUNT_SLOT], shadowCount);
        for (i32 layer = 0; layer < shadowCount; ++layer)
            shader.SetMatrix4f(locations[SHADOW_PROJECTION_START_SLOT + layer], _spotShadowMap->GetWorldToLightClip(layer));
    }
}

const rei::render::LightingRenderModule::LightLocations& rei::render::LightingRenderModule::GetLightLocations(const Shader& shader) const
{
    const auto revision = shader.GetProgramRevision();
    const auto previous = _lightLocations.find(revision);
    if (previous != _lightLocations.end()) return previous->second;
    static const auto names = []
    {
        std::array<std::string, LIGHT_UNIFORM_COUNT> values;
        values[0] = "_AmbientLight.Strength";
        values[1] = "_AmbientLight.Color";
        for (i32 i = 0; i < REI_MAX_POINT_LIGHTS_COUNT; ++i)
        {
            const auto prefix = "_PointLights[" + std::to_string(i) + "]";
            const auto slot = 2 + i * 4;
            values[slot] = prefix + ".Position";
            values[slot + 1] = prefix + ".Strength";
            values[slot + 2] = prefix + ".Range";
            values[slot + 3] = prefix + ".Color";
        }
        values[POINT_COUNT_SLOT] = "_PointLightsCount";
        for (i32 i = 0; i < REI_MAX_SPOT_LIGHTS_COUNT; ++i)
        {
            const auto prefix = "_SpotLights[" + std::to_string(i) + "]";
            const auto slot = SPOT_START_SLOT + i * SPOT_FIELDS_PER_LIGHT;
            values[slot] = prefix + ".Position";
            values[slot + 1] = prefix + ".Strength";
            values[slot + 2] = prefix + ".Range";
            values[slot + 3] = prefix + ".Color";
            values[slot + 4] = prefix + ".Direction";
            values[slot + 5] = prefix + ".InnerCosine";
            values[slot + 6] = prefix + ".OuterCosine";
            values[slot + 7] = "_SpotShadowLayers[" + std::to_string(i) + "]";
        }
        values[SPOT_COUNT_SLOT] = "_SpotLightsCount";
        values[SHADOW_COUNT_SLOT] = "_SpotShadowCount";
        for (i32 layer = 0; layer < SpotLightDepthMap::MAX_LIGHTS; ++layer)
            values[SHADOW_PROJECTION_START_SLOT + layer] = "_SpotShadowFromWorld[" + std::to_string(layer) + "]";
        values[DIRECTIONAL_STRENGTH_SLOT] = "_DirectionalLightStrength";
        values[DIRECTIONAL_COLOR_SLOT] = "_DirectionalLightColor";
        values[DIRECTIONAL_DIRECTION_SLOT] = "_DirectionalLightDirection";
        values[DIRECTIONAL_CASCADE_COUNT_SLOT] = "_DirectionalCascadeCount";
        values[DIRECTIONAL_CASCADE_DEBUG_SLOT] = "_DirectionalCascadeDebug";
        for (i32 cascade = 0; cascade < RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES; ++cascade)
        {
            const auto slot = DIRECTIONAL_CASCADE_START_SLOT + FIELDS_PER_DIRECTIONAL_CASCADE * cascade;
            values[slot] = "_DirectionalShadowFromWorld[" + std::to_string(cascade) + "]";
            values[slot + 1] = "_DirectionalCascadeFarDepth[" + std::to_string(cascade) + "]";
            values[slot + 2] = "_DirectionalCascadeBlendStart[" + std::to_string(cascade) + "]";
        }
        return values;
    }();
    LightLocations locations;
    for (u32 i = 0; i < LIGHT_UNIFORM_COUNT; ++i) locations[i] = shader.GetLocation(names[i]);
    return _lightLocations.emplace(revision, locations).first->second;
}
