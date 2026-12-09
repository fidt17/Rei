#include "pch.h"
#include "LightingRenderModule.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Frame/LightCollector.h"
#include "Modules/Render/Modules/CameraModule.h"

namespace rei::render
{
    namespace
    {
        std::span<const u64> SelectedIndices(const LightSelector::Selection& selected)
        {
            return std::span(selected.Indices).first(static_cast<size_t>(selected.Count));
        }
    }

    LightingRenderModule::LightingRenderModule(const std::shared_ptr<CameraModule>& cameraModule)
        : _cameraModule(cameraModule)
    {
    }

    void LightingRenderModule::OnBeforeRender(const RendererSettings& settings)
    {
        LightCollector::Collect(settings, _snapshot);
        auto& directional = _snapshot.Directional;
        const auto& view = _cameraModule->GetViewMatrix();
        directional.ViewDirection = glm::vec3(view * glm::vec4(static_cast<glm::vec3>(directional.WorldDirection), 0.0f));
        _selector.BeginFrame();
    }

    void LightingRenderModule::RenderShadowMaps(const std::span<const FrameMesh> meshes)
    {
        REI_PROFILE_SCOPE(profiling::markers::SHADOWS.Id);

        const auto& directional = _snapshot.Directional;
        const bool hasSpotLights = _snapshot.Settings.SpotLightLimit > 0 && !_snapshot.SpotLights.empty();
        if (!directional.CastShadows && !hasSpotLights) return;

        const auto casters = _shadowCasters.Collect(meshes);
        if (directional.CastShadows && _directionalDepthMap.Render(directional.WorldDirection, _cameraModule->GetViewMatrix(),
            _cameraModule->GetProjectionMatrix(), _snapshot.Settings.DirectionalShadows, casters))
        {
            _shadowMaps.Directional = &_directionalDepthMap;
        }

        if (hasSpotLights && _spotDepthMap.Render(_snapshot.SpotLights,
            _cameraModule->GetProjectionMatrix() * _cameraModule->GetViewMatrix(), _snapshot.Settings.SpotShadows, casters))
        {
            _shadowMaps.Spot = &_spotDepthMap;
        }

        _shadowCasters.Clear();
        LightShaderBindings::BindShadowMaps(_shadowMaps);
    }

    void LightingRenderModule::RenderSpotLightPreview(const RenderMode mode, const std::span<const FrameMesh> meshes)
    {
        const auto casters = _shadowCasters.Collect(meshes);
        if (_spotDepthMap.RenderPreview(_snapshot.SpotLights, _snapshot.Settings.SpotShadows.Resolution, casters))
        {
            if (mode == RenderMode::SpotLightDepth) _spotDepthPreview.Render(_spotDepthMap);
            else _spotShadowMask.Render(_spotDepthMap, _cameraModule->GetProjectionMatrix() * _cameraModule->GetViewMatrix(), casters);
        }
        _shadowCasters.Clear();
    }

    void LightingRenderModule::OnAfterRender()
    {
        LightShaderBindings::UnbindShadowMaps(_shadowMaps);
        _shadowMaps = {};
        _bindings.EndFrame();
        _selector.EndFrame();
    }

    void LightingRenderModule::Dispose()
    {
        _spotShadowMask.Dispose();
        _spotDepthPreview.Dispose();
        _spotDepthMap.Dispose();
        _directionalDepthMap.Dispose();
        _shadowMaps = {};
    }

    void LightingRenderModule::SetLightValues(const Shader& shader, const math::Bounds& localBounds, const glm::mat4& modelMatrix, const ecs::Entity object) const
    {
        REI_PROFILE_SCOPE(profiling::markers::LIGHTING_APPLY.Id);
        const auto& program = _bindings.GetProgram(shader);
        const auto selected = SelectLights(program, localBounds, modelMatrix, object);
        _bindings.Apply(shader, program, {_snapshot, _shadowMaps, *_cameraModule}, selected);
    }

    LightShaderBindings::ObjectLights LightingRenderModule::SelectLights(const Shader& shader, const math::Bounds& localBounds,
        const glm::mat4& modelMatrix, const ecs::Entity object) const
    {
        return SelectLights(_bindings.GetProgram(shader), localBounds, modelMatrix, object);
    }

    LightShaderBindings::ObjectLights LightingRenderModule::SelectLights(const LightShaderBindings::Program& program,
        const math::Bounds& localBounds, const glm::mat4& modelMatrix, const ecs::Entity object) const
    {
        LightShaderBindings::ObjectLights selected;
        if (program.UsesLocalLights())
        {
            selected.Point = SelectedIndices(_selector.Select(localBounds, modelMatrix, object, _snapshot));
            profiling::Count(profiling::markers::LIGHTING_OBJECTS.Id);
        }
        if (program.UsesSpotLights())
        {
            selected.Spot = SelectedIndices(_selector.SelectSpots(localBounds, modelMatrix, object, _snapshot));
        }

        return selected;
    }

    void LightingRenderModule::ApplyLights(const Shader& shader, const LightShaderBindings::ObjectLights& selected) const
    {
        REI_PROFILE_SCOPE(profiling::markers::LIGHTING_APPLY.Id);
        _bindings.Apply(shader, _bindings.GetProgram(shader), {_snapshot, _shadowMaps, *_cameraModule}, selected);
    }
}
