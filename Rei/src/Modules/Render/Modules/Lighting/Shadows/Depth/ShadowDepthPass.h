#pragma once
#include "Common/Primitives.h"
#include "Common/Profiling/GpuTimer.h"
#include "Modules/Render/Batching/MeshBatchBuilder.h"
#include "glm/mat4x4.hpp"
#include <span>

namespace rei::render
{
    struct ShadowCaster;

    class ShadowDepthPass
    {
    public:
        struct LayerProfile
        {
            u64 Marker;
            u64 CasterSubmissions;
            u64 MeshDraws;
            profiling::GpuTimer Timer;
        };

        ShadowDepthPass(i32 resolution, i32 layerCapacity)
            : _resolution(resolution), _layerCapacity(layerCapacity) {}

        void SetResolution(i32 resolution);
        bool Render(std::span<const glm::mat4> worldToLight, std::span<const ShadowCaster> casters, std::span<LayerProfile> layerProfiles = {},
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

        LayerResult RenderLayer(i32 layer, const glm::mat4& worldToLight, std::span<const ShadowCaster> casters);
        u64 BuildBatches(const glm::mat4& worldToLight, std::span<const ShadowCaster> casters);
        u64 DrawBatches() const;

        MeshBatchBuilder _batches;
        i32 _resolution;
        i32 _layerCapacity;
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
