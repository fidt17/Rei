#pragma once

#include "Common/Primitives.h"
#include "Ecs/Entity.h"
#include "ShadowDepthPass.h"
#include <array>

namespace rei::render
{
    class SpotLightDepthMap
    {
    public:
        bool Render(bool requireShadowCaster = false);
        void Dispose() { _depthPass.Dispose(); }

        static constexpr i32 MAX_LIGHTS = 2;

        ShadowDepthPass& GetDepthPass() { return _depthPass; }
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

        void UpdateProjections(bool requireShadowCaster);

        static constexpr f32 NEAR_CLIP = 0.10f;
        ShadowDepthPass _depthPass{1024, MAX_LIGHTS};
        std::array<Projection, MAX_LIGHTS> _projections{};
        i32 _layerCount = 0;
    };
}
