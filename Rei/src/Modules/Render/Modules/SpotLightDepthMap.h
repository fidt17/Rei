#pragma once

#include "Common/Primitives.h"
#include "Ecs/Entity.h"
#include "glm/mat4x4.hpp"
#include <array>

namespace rei::render
{
    class SpotLightDepthMap
    {
    public:
        bool Render(bool requireShadowCaster = false);
        void Dispose();

        static constexpr i32 MAX_LIGHTS = 2;

        u32 GetTexture() const { return _texture; }
        u32 GetComparisonSampler() const { return _comparisonSampler; }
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

        bool Initialize();
        void UpdateProjections(bool requireShadowCaster);

        static constexpr f32 NEAR_CLIP = 0.10f;
        bool _initialized = false;
        u32 _framebuffer = 0;
        u32 _texture = 0;
        u32 _comparisonSampler = 0;
        u32 _program = 0;
        i32 _modelToLightClipLocation = -1;
        std::array<Projection, MAX_LIGHTS> _projections{};
        i32 _layerCount = 0;
    };
}
