#pragma once
#include <memory>

#include "Frame/LightSelector.h"
#include "LightShaderBindings.h"

namespace rei::render
{
    class CameraModule;
    class Shader;

    class LightingRenderModule
    {
    public:
        explicit LightingRenderModule(const std::shared_ptr<CameraModule>& cameraModule);

        void OnBeforeRender();
        void RenderShadowMaps(DirectionalLightDepthMap& directionalMap, SpotLightDepthMap& spotMap);
        const RendererSettings::SpotShadows& GetSpotShadows() const { return _snapshot.Settings.SpotShadows; }
        void OnAfterRender();

        void SetLightValues(const Shader& shader, const math::Bounds& localBounds = {},
            const glm::mat4& modelMatrix = glm::mat4(1), ecs::Entity object = ecs::NULL_ENTITY) const;

    private:
        std::shared_ptr<CameraModule> _cameraModule;

        LightSnapshot _snapshot;
        ShadowMaps _shadowMaps;
        LightSelector _selector;
        LightShaderBindings _bindings;
    };
}
