#include "pch.h"
#include "LightingRenderModule.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Frame/LightCollector.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Shadows/DirectionalLightDepthMap.h"
#include "Shadows/SpotLightDepthMap.h"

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

    void LightingRenderModule::OnBeforeRender()
    {
        LightCollector::Collect(_cameraModule->GetCamera(), _snapshot);
        _selector.BeginFrame();
    }

    void LightingRenderModule::RenderShadowMaps(DirectionalLightDepthMap& directionalMap, SpotLightDepthMap& spotMap)
    {
        const auto& directional = _snapshot.Directional;
        if (directional.CastShadows && directionalMap.Render(directional.Direction, _cameraModule->GetViewMatrix(),
            _cameraModule->GetProjectionMatrix(), _snapshot.Settings.DirectionalShadows))
        {
            _shadowMaps.Directional = &directionalMap;
        }

        const bool hasSpotLights = _snapshot.Settings.SpotLightLimit > 0 && !_snapshot.SpotLights.empty();
        if (hasSpotLights && spotMap.Render(_snapshot.Settings.SpotShadows, true))
        {
            _shadowMaps.Spot = &spotMap;
        }

        LightShaderBindings::BindShadowMaps(_shadowMaps);
    }

    void LightingRenderModule::OnAfterRender()
    {
        LightShaderBindings::UnbindShadowMaps(_shadowMaps);
        _shadowMaps = {};
        _bindings.EndFrame();
        _selector.EndFrame();
    }

    void LightingRenderModule::SetLightValues(const Shader& shader, const math::Bounds& localBounds, const glm::mat4& modelMatrix, const ecs::Entity object) const
    {
        REI_PROFILE_SCOPE(profiling::markers::LIGHTING_APPLY.Id);

        const auto& program = _bindings.GetProgram(shader);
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

        _bindings.Apply(shader, program, {_snapshot, _shadowMaps, *_cameraModule}, selected);
    }
}
