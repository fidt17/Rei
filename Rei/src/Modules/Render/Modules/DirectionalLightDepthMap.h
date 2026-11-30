#pragma once
#include "ShadowDepthPass.h"
#include "rei_data_assets/render/RendererSettings.h"
#include "glm/vec3.hpp"
#include <array>

namespace rei::render
{
    class DirectionalLightDepthMap
    {
    public:
        static constexpr i32 MAX_CASCADES = RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES;

        bool Render(const glm::vec3& direction, const glm::mat4& cameraView, const glm::mat4& cameraProjection, i32 requestedCascades);
        void Dispose() { _depthPass.Dispose(); }
        ShadowDepthPass& GetDepthPass() { return _depthPass; }
        i32 GetCascadeCount() const { return _cascadeCount; }
        const glm::mat4& GetWorldToLightClip(i32 cascade) const { return _worldToLightClip[cascade]; }
        f32 GetCascadeFarDepth(i32 cascade) const { return _cascadeFarDepths[cascade]; }
        f32 GetCascadeBlendStart(i32 cascade) const { return _cascadeBlendStarts[cascade]; }

    private:
        static constexpr i32 RESOLUTION = 1024;
        ShadowDepthPass _depthPass{RESOLUTION, MAX_CASCADES};
        std::array<glm::mat4, MAX_CASCADES> _worldToLightClip{};
        std::array<f32, MAX_CASCADES> _cascadeFarDepths{};
        std::array<f32, MAX_CASCADES> _cascadeBlendStarts{};
        i32 _cascadeCount = 0;
    };
}
