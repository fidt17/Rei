#include "pch.h"
#include "DirectionalLightDepthMap.h"

bool rei::render::DirectionalLightDepthMap::Render(
    const glm::vec3& direction, const glm::mat4& cameraView, const glm::mat4& cameraProjection, const RendererSettings::DirectionalShadows& settings,
    const std::span<const ShadowCaster> casters)
{
    REI_PROFILE_SCOPE(profiling::markers::DIRECTIONAL_SHADOWS.Id, _gpuShadows);

    _cascadeCount = 0;
    if (!BuildDirectionalShadowCascades(direction, cameraView, cameraProjection, settings, _cascades)) return false;

    _depthPass.SetResolution(settings.Resolution);
    const auto layers = std::span(_cascades.Projections).first(static_cast<size_t>(settings.Count));
    if (!_depthPass.Render(layers, casters, _cascadeProfiles)) return false;

    _cascadeCount = settings.Count;
    return true;
}

void rei::render::DirectionalLightDepthMap::Dispose()
{
    _depthPass.Dispose();
    _gpuShadows.Dispose();
    for (auto& profile : _cascadeProfiles) profile.Timer.Dispose();
}
