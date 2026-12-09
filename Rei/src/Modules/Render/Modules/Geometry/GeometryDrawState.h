#pragma once

#include "Common/Math/Bounds.h"
#include "Modules/Render/Modules/Lighting/LightShaderBindings.h"
#include <unordered_map>

namespace rei::render
{
    class CameraModule;
    class LightingRenderModule;
    class Material;
    class Shader;

    class GeometryDrawState
    {
    public:
        GeometryDrawState(const CameraModule& camera, const LightingRenderModule& lighting);
        ~GeometryDrawState();
        GeometryDrawState(const GeometryDrawState&) = delete;
        GeometryDrawState& operator=(const GeometryDrawState&) = delete;

        bool ReceivesAmbientOcclusion(const Material& material) const;
        void ApplyObject(const Shader& shader, const glm::mat4& modelMatrix, const math::Bounds& bounds, ecs::Entity entity, bool receivesAmbientOcclusion = false);
        void ApplyBatch(const Shader& shader, const glm::mat4& modelMatrix, const LightShaderBindings::ObjectLights& lights, bool receivesAmbientOcclusion);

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
