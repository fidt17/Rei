#pragma once

#include "Common/Math/Bounds.h"
#include "Modules/Render/Modules/Lighting/LightShaderBindings.h"
#include <unordered_map>

namespace rei::render
{
    class CameraModule;
    class LightingRenderModule;
    class Shader;

    class GeometryDrawState
    {
    public:
        GeometryDrawState(const CameraModule& camera, const LightingRenderModule& lighting);
        ~GeometryDrawState();
        GeometryDrawState(const GeometryDrawState&) = delete;
        GeometryDrawState& operator=(const GeometryDrawState&) = delete;

        void ApplyObject(const Shader& shader, const glm::mat4& modelMatrix, const math::Bounds& bounds, ecs::Entity entity);
        void ApplyBatch(const Shader& shader, const glm::mat4& modelMatrix, const LightShaderBindings::ObjectLights& lights);

    private:
        void SetBlending(bool enabled);
        void SetModelMatrices(const Shader& shader, const glm::mat4& modelMatrix);

        const CameraModule& _camera;
        const LightingRenderModule& _lighting;
        const bool _initialBlendEnabled;
        bool _blendEnabled;
        std::unordered_map<u64, i32> _modelLocations;
    };
}
