#pragma once
#include <memory>

#include "Frame/LightSelector.h"
#include "LightShaderBindings.h"
#include "Modules/Render/RenderScenario/RenderMode.h"
#include "Shadows/Debug/SpotLightDepthPreview.h"
#include "Shadows/Debug/SpotLightShadowMask.h"
#include "Shadows/Depth/ShadowCasterList.h"
#include "Shadows/Maps/DirectionalLightDepthMap.h"
#include "Shadows/Maps/SpotLightDepthMap.h"
#include "rei_data_assets/render/RendererSettings.h"

namespace rei::render
{
    class CameraModule;
    class FrameModelMatrices;
    class Shader;

    class LightingRenderModule
    {
    public:
        LightingRenderModule(const std::shared_ptr<CameraModule>& cameraModule, FrameModelMatrices& modelMatrices);

        void OnBeforeRender(const RendererSettings& settings = RendererSettings::Fallback());
        void RenderShadowMaps();
        void RenderSpotLightPreview(RenderMode mode);
        void OnAfterRender();
        void Dispose();

        void SetLightValues(const Shader& shader, const math::Bounds& localBounds = {},
            const glm::mat4& modelMatrix = glm::mat4(1), ecs::Entity object = ecs::NULL_ENTITY) const;

    private:
        std::shared_ptr<CameraModule> _cameraModule;

        LightSnapshot _snapshot;
        ShadowCasterList _shadowCasters;
        DirectionalLightDepthMap _directionalDepthMap;
        SpotLightDepthMap _spotDepthMap;
        SpotLightDepthPreview _spotDepthPreview;
        SpotLightShadowMask _spotShadowMask;
        ShadowMaps _shadowMaps;
        LightSelector _selector;
        LightShaderBindings _bindings;
    };
}
