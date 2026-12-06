#pragma once
#include "Common/Primitives.h"
#include "Common/Profiling/GpuTimer.h"
#include "glm/mat4x4.hpp"
#include <span>

namespace rei::render
{
    struct ShadowCaster;
    class ShadowCasterList;

    class ShadowDepthPass
    {
    public:
        enum class CasterCulling { Disabled, Projection };

        struct LayerProfile
        {
            u64 Marker;
            profiling::GpuTimer Timer;
        };

        ShadowDepthPass(i32 resolution, i32 layerCapacity, ShadowCasterList& casters, CasterCulling culling = CasterCulling::Disabled)
            : _casters(casters), _culling(culling), _resolution(resolution), _layerCapacity(layerCapacity) {}

        void SetResolution(i32 resolution);
        bool Render(std::span<const glm::mat4> worldToLight, std::span<LayerProfile> layerProfiles = {});
        void Bind(i32 unit);
        void Unbind();
        void Dispose();

        u32 GetTexture() const { return _texture; }
        u32 GetComparisonSampler() const { return _comparisonSampler; }

    private:
        bool Initialize();
        void RenderLayer(i32 layer, const glm::mat4& worldToLight, std::span<const ShadowCaster> casters) const;

        ShadowCasterList& _casters;
        const CasterCulling _culling;
        i32 _resolution;
        i32 _layerCapacity;
        u32 _framebuffer = 0;
        u32 _texture = 0;
        u32 _comparisonSampler = 0;
        u32 _program = 0;
        i32 _modelToLightClipLocation = -1;
        i32 _boundUnit = -1;
        i32 _previousTexture = 0;
        i32 _previousSampler = 0;
    };
}
