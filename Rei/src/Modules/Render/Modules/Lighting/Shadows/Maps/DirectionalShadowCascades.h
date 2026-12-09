#pragma once
#include "../Depth/ShadowProjection.h"
#include "rei_data_assets/render/RendererSettings.h"
#include <array>

namespace rei::render
{
    struct DirectionalShadowCascades
    {
        struct SplitDepths
        {
            f32 Far;
            f32 BlendStart;
        };

        std::array<ShadowProjection, RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES> Projections{};
        std::array<SplitDepths, RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES> Depths{};
    };

    bool BuildDirectionalShadowCascades(const glm::vec3& lightDirection, const glm::mat4& cameraView, const glm::mat4& cameraProjection,
        const RendererSettings::DirectionalShadows& settings, DirectionalShadowCascades& cascades);
}
