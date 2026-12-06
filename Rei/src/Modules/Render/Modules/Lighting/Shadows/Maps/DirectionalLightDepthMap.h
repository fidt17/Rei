#pragma once
#include "../Depth/ShadowDepthPass.h"
#include "rei_data_assets/render/RendererSettings.h"
#include "glm/vec3.hpp"
#include <array>

namespace rei::render
{
    class DirectionalLightDepthMap
    {
    public:
        static constexpr i32 MAX_CASCADES = RendererSettings::MAX_DIRECTIONAL_SHADOW_CASCADES;

        DirectionalLightDepthMap() : _depthPass(1024, MAX_CASCADES) {}

        bool Render(const glm::vec3& direction, const glm::mat4& cameraView, const glm::mat4& cameraProjection, const RendererSettings::DirectionalShadows& settings, std::span<const ShadowCaster> casters);
        void Dispose();
        void Bind(i32 unit) { _depthPass.Bind(unit); }
        void Unbind() { _depthPass.Unbind(); }
        i32 GetCascadeCount() const { return _cascadeCount; }
        const glm::mat4& GetWorldToLightClip(i32 cascade) const { return _worldToLightClip[cascade]; }
        f32 GetCascadeFarDepth(i32 cascade) const { return _cascadeFarDepths[cascade]; }
        f32 GetCascadeBlendStart(i32 cascade) const { return _cascadeBlendStarts[cascade]; }

    private:
        profiling::GpuTimer _gpuShadows{profiling::markers::GPU_DIRECTIONAL_SHADOWS_NS.Id, profiling::markers::GPU_DIRECTIONAL_SHADOWS_SAMPLES.Id};
        std::array<ShadowDepthPass::LayerProfile, MAX_CASCADES> _cascadeProfiles{{
            {profiling::markers::CASCADE_1.Id, profiling::markers::CASCADE_1_CASTER_SUBMISSIONS.Id, profiling::markers::CASCADE_1_MESH_DRAWS.Id,
                {profiling::markers::GPU_CASCADE_1_NS.Id, profiling::markers::GPU_CASCADE_1_SAMPLES.Id}},
            {profiling::markers::CASCADE_2.Id, profiling::markers::CASCADE_2_CASTER_SUBMISSIONS.Id, profiling::markers::CASCADE_2_MESH_DRAWS.Id,
                {profiling::markers::GPU_CASCADE_2_NS.Id, profiling::markers::GPU_CASCADE_2_SAMPLES.Id}},
            {profiling::markers::CASCADE_3.Id, profiling::markers::CASCADE_3_CASTER_SUBMISSIONS.Id, profiling::markers::CASCADE_3_MESH_DRAWS.Id,
                {profiling::markers::GPU_CASCADE_3_NS.Id, profiling::markers::GPU_CASCADE_3_SAMPLES.Id}},
            {profiling::markers::CASCADE_4.Id, profiling::markers::CASCADE_4_CASTER_SUBMISSIONS.Id, profiling::markers::CASCADE_4_MESH_DRAWS.Id,
                {profiling::markers::GPU_CASCADE_4_NS.Id, profiling::markers::GPU_CASCADE_4_SAMPLES.Id}},
        }};
        ShadowDepthPass _depthPass;
        std::array<glm::mat4, MAX_CASCADES> _worldToLightClip{};
        std::array<f32, MAX_CASCADES> _cascadeFarDepths{};
        std::array<f32, MAX_CASCADES> _cascadeBlendStarts{};
        i32 _cascadeCount = 0;
    };
}
