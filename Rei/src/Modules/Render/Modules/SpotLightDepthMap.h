#pragma once

#include "Common/Primitives.h"
#include "Ecs/Entity.h"
#include "glm/mat4x4.hpp"

namespace rei::render
{
    class SpotLightDepthMap
    {
    public:
        bool Render(bool requireShadowCaster = false);
        void Dispose();

        u32 GetTexture() const { return _texture; }
        u32 GetComparisonSampler() const { return _comparisonSampler; }
        ecs::Entity GetLight() const { return _light; }
        const glm::mat4& GetWorldToLightClip() const { return _worldToLightClip; }
        f32 GetNearClip() const { return NEAR_CLIP; }
        f32 GetFarClip() const { return _farClip; }
        f32 GetConeSlope() const { return _coneSlope; }

    private:
        bool Initialize();
        bool UpdateProjection(bool requireShadowCaster);

        static constexpr f32 NEAR_CLIP = 0.10f;
        bool _initialized = false;
        u32 _framebuffer = 0;
        u32 _texture = 0;
        u32 _comparisonSampler = 0;
        u32 _program = 0;
        i32 _modelToLightClipLocation = -1;
        ecs::Entity _light = ecs::NULL_ENTITY;
        glm::mat4 _worldToLightClip{1.0f};
        f32 _farClip = 0;
        f32 _coneSlope = 0;
    };
}
