#pragma once
#include "ShadowProjection.h"
#include "Common/Primitives.h"
#include "Common/Profiling/GpuTimer.h"
#include "Modules/Assets/Core/AssetRef.h"
#include "Modules/Render/Batching/MeshBatchBuilder.h"
#include <span>

namespace rei::render
{
    class Shader;
    struct ShadowCaster;

    class ShadowDepthPass
    {
    public:
        enum class DepthMode { Clip, Clamp };

        struct LayerProfile
        {
            u64 Marker;
            u64 CasterSubmissions;
            u64 MeshDraws;
            profiling::GpuTimer Timer;
        };

        ShadowDepthPass(i32 resolution, i32 layerCapacity, DepthMode depthMode = DepthMode::Clip)
            : _resolution(resolution), _layerCapacity(layerCapacity), _depthMode(depthMode) {}

        void SetResolution(i32 resolution);
        bool Render(std::span<const ShadowProjection> layers, std::span<const ShadowCaster> casters, std::span<LayerProfile> layerProfiles = {},
            u64 drawCounter = 0);
        void Bind(i32 unit);
        void Unbind();
        void Dispose();

        u32 GetTexture() const { return _texture; }
        u32 GetComparisonSampler() const { return _comparisonSampler; }

    private:
        bool Initialize();
        struct LayerResult
        {
            u64 CasterSubmissions;
            u64 Draws;
        };

        LayerResult RenderLayer(i32 layerIndex, const ShadowProjection& projection, std::span<const ShadowCaster> casters);
        u64 BuildBatches(const ShadowProjection& projection, std::span<const ShadowCaster> casters);
        u64 DrawBatches() const;
        u64 DrawCutouts();

        struct ProjectedCutout
        {
            std::reference_wrapper<const ShadowCaster> Caster;
            glm::mat4 ModelToLightClip;
        };

        MeshBatchBuilder _batches;
        std::vector<ProjectedCutout> _cutouts;
        assets::AssetRef<Shader> _cutoutShader;
        i32 _resolution;
        i32 _layerCapacity;
        DepthMode _depthMode;
        u32 _framebuffer = 0;
        u32 _texture = 0;
        u32 _comparisonSampler = 0;
        u32 _program = 0;
        u32 _instancedProgram = 0;
        i32 _modelToLightClipLocation = -1;
        i32 _boundUnit = -1;
        i32 _previousTexture = 0;
        i32 _previousSampler = 0;
    };
}
