#pragma once

#include "Common/Primitives.h"
#include "Ecs/Entity.h"
#include "../Depth/ShadowDepthPass.h"
#include "../../Frame/LightSnapshot.h"
#include "rei_data_assets/render/RendererSettings.h"
#include <array>
#include <optional>
#include <span>

namespace rei::render
{
    class SpotLightDepthMap
    {
    public:
        SpotLightDepthMap() : _depthPass(1024, MAX_LIGHTS) {}

        bool Render(std::span<const LightSnapshot::SpotLightData> lights, const glm::mat4& worldToCameraClip,
            const RendererSettings::SpotShadows& settings, std::span<const ShadowCaster> casters);
        bool RenderPreview(std::span<const LightSnapshot::SpotLightData> lights, i32 resolution, std::span<const ShadowCaster> casters);
        void Dispose();

        static constexpr i32 MAX_LIGHTS = RendererSettings::MAX_SPOT_SHADOW_CASTERS;

        void Bind(i32 unit) { _depthPass.Bind(unit); }
        void Unbind() { _depthPass.Unbind(); }
        u32 GetTexture() const { return _depthPass.GetTexture(); }
        u32 GetComparisonSampler() const { return _depthPass.GetComparisonSampler(); }
        i32 GetLayerCount() const { return _layerCount; }
        i32 FindLayer(ecs::Entity light) const;
        const glm::mat4& GetWorldToLightClip(i32 layer = 0) const { return _projections[layer].WorldToLightClip; }
        f32 GetNearClip() const { return NEAR_CLIP; }
        f32 GetFarClip() const { return _projections[0].FarClip; }
        f32 GetConeSlope() const { return _projections[0].ConeSlope; }

    private:
        struct Projection
        {
            ecs::Entity Light = ecs::NULL_ENTITY;
            glm::mat4 WorldToLightClip{1.0f};
            f32 FarClip = 0;
            f32 ConeSlope = 0;
        };

        bool RenderDepth(i32 resolution, std::span<const ShadowCaster> casters);
        void UpdateProjections(std::span<const LightSnapshot::SpotLightData> lights, i32 limit, const std::optional<glm::mat4>& worldToCameraClip);

        static constexpr f32 NEAR_CLIP = 0.10f;
        profiling::GpuTimer _gpuShadows{profiling::markers::GPU_SPOT_SHADOWS_NS.Id, profiling::markers::GPU_SPOT_SHADOWS_SAMPLES.Id};
        ShadowDepthPass _depthPass;
        std::array<Projection, MAX_LIGHTS> _projections{};
        i32 _layerCount = 0;
    };
}
