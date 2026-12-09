#include "pch.h"
#include "LightShaderBindings.h"

#include <algorithm>
#include <utility>

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Shaders/Shader.h"
#include "Shadows/Maps/DirectionalLightDepthMap.h"
#include "Shadows/Maps/SpotLightDepthMap.h"
#include "glad/glad.h"

namespace rei::render
{
    void LightShaderBindings::BindShadowMaps(const ShadowMaps& maps)
    {
        if (maps.Directional) maps.Directional->Bind(Shader::GetDirectionalShadowTextureUnit());
        if (maps.Spot) maps.Spot->Bind(Shader::GetSpotShadowTextureUnit());
    }

    void LightShaderBindings::UnbindShadowMaps(const ShadowMaps& maps)
    {
        if (maps.Spot) maps.Spot->Unbind();
        if (maps.Directional) maps.Directional->Unbind();
    }

    void LightShaderBindings::BindAmbientOcclusion(const u32 texture)
    {
        i32 activeUnit = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeUnit);
        glActiveTexture(GL_TEXTURE0 + Shader::GetAmbientOcclusionTextureUnit());
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(activeUnit);
    }

    void LightShaderBindings::EndAmbientOcclusion()
    {
        for (auto& [revision, program] : _programs)
        {
            if (!program._ambientOcclusionShader) continue;
            program._ambientOcclusionShader->get().SetInt(program._ambientOcclusionEnabled, 0);
            program._ambientOcclusionShader.reset();
        }
    }

    void LightShaderBindings::EndFrame()
    {
        _programs.clear();
    }

    void LightShaderBindings::Apply(const Shader& shader, const Program& program, const FrameLights& frame, const ObjectLights& object) const
    {
        profiling::UniformPhaseScope phase(profiling::UniformPhase::Lighting);
        Shader::UniformBatch uniforms(shader, false, Shader::UniformBatch::UploadPolicy::Changed);
        const auto& locations = program._locations;
        const auto usesPointLights = program.UsesLocalLights();
        // External uniform writes can invalidate slots that were already cleared.
        if (usesPointLights && program._pointUniformRevision != shader.GetUniformCacheRevision())
            program._previousPointCount = REI_MAX_POINT_LIGHTS_COUNT;

        shader.SetFloat(locations[0], frame.Snapshot.Ambient.Strength);
        shader.SetLinearColor(locations[1], frame.Snapshot.Ambient.LinearColor);
        if (program._ambientOcclusionEnabled >= 0)
        {
            shader.SetInt(program._ambientOcclusionEnabled, frame.AmbientOcclusionEnabled);
            if (frame.AmbientOcclusionEnabled) program._ambientOcclusionShader = std::cref(shader);
            else program._ambientOcclusionShader.reset();
        }
        SetDirectionalValues(shader, program, frame);
        if (usesPointLights) SetPointValues(shader, program, frame.Snapshot, object.Point);
        if (program.UsesSpotLights()) SetSpotValues(shader, program, frame, object.Spot);
        if (usesPointLights) program._pointUniformRevision = shader.GetUniformCacheRevision();
    }

    void LightShaderBindings::SetDirectionalValues(const Shader& shader, const Program& program, const FrameLights& frame)
    {
        const auto& locations = program._locations;
        if (locations[DIRECTIONAL_STRENGTH_SLOT] >= 0)
        {
            const auto& light = frame.Snapshot.Directional;
            shader.SetFloat(locations[DIRECTIONAL_STRENGTH_SLOT], light.Strength);
            shader.SetLinearColor(locations[DIRECTIONAL_COLOR_SLOT], light.LinearColor);
            shader.SetVector3(locations[DIRECTIONAL_DIRECTION_SLOT], light.ViewDirection);
        }
        if (locations[DIRECTIONAL_CASCADE_COUNT_SLOT] < 0 && locations[DIRECTIONAL_CASCADE_START_SLOT] < 0) return;

        const auto* map = frame.Shadows.Directional;
        const auto count = map ? map->GetCascadeCount() : 0;
        shader.SetInt(locations[DIRECTIONAL_CASCADE_COUNT_SLOT], count);
        if (!map || locations[DIRECTIONAL_CASCADE_START_SLOT] < 0 || std::exchange(program._directionalProjectionsSet, true)) return;

        for (i32 cascade = 0; cascade < count; ++cascade)
        {
            const auto slot = DIRECTIONAL_CASCADE_START_SLOT + FIELDS_PER_DIRECTIONAL_CASCADE * cascade;
            shader.SetMatrix4f(locations[slot], map->GetWorldToLightClip(cascade));
            shader.SetFloat(locations[slot + 1], map->GetCascadeFarDepth(cascade));
            shader.SetFloat(locations[slot + 2], map->GetCascadeBlendStart(cascade));
        }
    }

    void LightShaderBindings::SetPointValues(const Shader& shader, const Program& program, const LightSnapshot& snapshot, const std::span<const u64> lights)
    {
        const auto& locations = program._locations;
        const auto count = static_cast<i32>(std::min(lights.size(), static_cast<size_t>(REI_MAX_POINT_LIGHTS_COUNT)));
        const auto slotsToWrite = std::max(count, std::exchange(program._previousPointCount, count));
        profiling::Count(profiling::markers::LIGHTING_SELECTED.Id, count);
        const LightSnapshot::PointLightData empty{};
        for (i32 i = 0; i < slotsToWrite; ++i)
        {
            const auto& light = i < count ? snapshot.PointLights[lights[i]] : empty;
            const auto slot = 2 + i * 4;
            shader.SetVector3(locations[slot], light.Position);
            shader.SetFloat(locations[slot + 1], light.Strength);
            shader.SetFloat(locations[slot + 2], light.Range);
            shader.SetLinearColor(locations[slot + 3], light.LinearColor);
        }
        shader.SetInt(locations[POINT_COUNT_SLOT], count);
    }

    void LightShaderBindings::SetSpotValues(const Shader& shader, const Program& program, const FrameLights& frame, const std::span<const u64> lights)
    {
        const auto& locations = program._locations;
        if (lights.empty() && locations[SPOT_COUNT_SLOT] >= 0)
        {
            shader.SetInt(locations[SPOT_COUNT_SLOT], 0);
            return;
        }

        const auto count = static_cast<i32>(lights.size());
        profiling::Count(profiling::markers::LIGHTING_SELECTED.Id, count);
        const LightSnapshot::SpotLightData empty{};
        const auto& view = frame.Camera.GetViewMatrix();
        const auto* map = frame.Shadows.Spot;
        for (i32 i = 0; i < REI_MAX_SPOT_LIGHTS_COUNT; ++i)
        {
            const auto& light = i < count ? frame.Snapshot.SpotLights[lights[i]] : empty;
            const auto slot = SPOT_START_SLOT + i * SPOT_FIELDS_PER_LIGHT;
            const auto layer = i < count && map ? map->FindLayer(light.Entity) : -1;
            shader.SetInt(locations[slot + 7], layer + 1);
            shader.SetVector3(locations[slot], i < count ? glm::vec3(view * glm::vec4(static_cast<glm::vec3>(light.Position), 1)) : glm::vec3(0));
            shader.SetFloat(locations[slot + 1], light.Strength);
            shader.SetFloat(locations[slot + 2], light.Range);
            shader.SetLinearColor(locations[slot + 3], light.LinearColor);
            shader.SetVector3(locations[slot + 4], glm::vec3(view * glm::vec4(static_cast<glm::vec3>(light.Direction), 0)));
            shader.SetFloat(locations[slot + 5], light.InnerCosine);
            shader.SetFloat(locations[slot + 6], light.OuterCosine);
        }
        shader.SetInt(locations[SPOT_COUNT_SLOT], count);

        if (!program._hasSpotShadowSampler || std::exchange(program._spotProjectionsSet, true)) return;

        const auto shadowCount = map ? map->GetLayerCount() : 0;
        shader.SetInt(locations[SHADOW_COUNT_SLOT], shadowCount);
        for (i32 layer = 0; layer < shadowCount; ++layer)
        {
            shader.SetMatrix4f(locations[SHADOW_PROJECTION_START_SLOT + layer], map->GetWorldToLightClip(layer));
        }
    }

    const LightShaderBindings::Program& LightShaderBindings::GetProgram(const Shader& shader) const
    {
        const auto revision = shader.GetProgramRevision();
        const auto previous = _programs.find(revision);
        if (previous != _programs.end()) return previous->second;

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
            for (i32 cascade = 0; cascade < RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES; ++cascade)
            {
                const auto slot = DIRECTIONAL_CASCADE_START_SLOT + FIELDS_PER_DIRECTIONAL_CASCADE * cascade;
                values[slot] = "_DirectionalShadowFromWorld[" + std::to_string(cascade) + "]";
                values[slot + 1] = "_DirectionalCascadeFarDepth[" + std::to_string(cascade) + "]";
                values[slot + 2] = "_DirectionalCascadeBlendStart[" + std::to_string(cascade) + "]";
            }
            return values;
        }();

        Program program;
        program._ambientOcclusionEnabled = shader.GetLocation(Shader::AMBIENT_OCCLUSION_ENABLED);
        auto& locations = program._locations;
        for (u32 i = 0; i < LIGHT_UNIFORM_COUNT; ++i) locations[i] = shader.GetLocation(names[i]);

        // Custom shaders can use individual light uniforms without declaring a count.
        const auto present = [](const i32 location) { return location >= 0; };
        program._usesLocalLights = std::any_of(locations.begin() + 2, locations.begin() + DIRECTIONAL_STRENGTH_SLOT, present);
        program._usesSpotLights = std::any_of(locations.begin() + SPOT_START_SLOT, locations.begin() + DIRECTIONAL_STRENGTH_SLOT, present);
        program._hasSpotShadowSampler = locations[SHADOW_COUNT_SLOT] >= 0 && shader.GetLocation("_SpotShadowDepth") >= 0;
        return _programs.emplace(revision, program).first->second;
    }
}
