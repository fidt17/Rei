#include "pch.h"
#include "GeometryDrawState.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Modules/Lighting/LightingRenderModule.h"
#include "Modules/Render/Shaders/Shader.h"
#include "Modules/Render/Shaders/ShaderBlendMode.h"
#include "glad/glad.h"

namespace rei::render
{
    GeometryDrawState::GeometryDrawState(const CameraModule& camera, const LightingRenderModule& lighting)
        : _camera(camera), _lighting(lighting),
          _initialBlendEnabled(glIsEnabled(GL_BLEND) == GL_TRUE), _blendEnabled(_initialBlendEnabled)
    {
    }

    GeometryDrawState::~GeometryDrawState()
    {
        SetBlending(_initialBlendEnabled);
    }

    void GeometryDrawState::ApplyObject(const Shader& shader, const glm::mat4& modelMatrix, const math::Bounds& bounds, const ecs::Entity entity)
    {
        SetBlending(shader.GetBlendMode() == ShaderBlendMode::Alpha);
        _lighting.SetLightValues(shader, bounds, modelMatrix, entity);
        SetModelMatrices(shader, modelMatrix);
    }

    void GeometryDrawState::ApplyBatch(const Shader& shader, const glm::mat4& modelMatrix, const LightShaderBindings::ObjectLights& lights)
    {
        SetBlending(shader.GetBlendMode() == ShaderBlendMode::Alpha);
        _lighting.ApplyLights(shader, lights);
        SetModelMatrices(shader, modelMatrix);
    }

    void GeometryDrawState::SetBlending(const bool enabled)
    {
        if (_blendEnabled == enabled) return;
        if (enabled) glEnable(GL_BLEND);
        else glDisable(GL_BLEND);
        _blendEnabled = enabled;
    }

    void GeometryDrawState::SetModelMatrices(const Shader& shader, const glm::mat4& modelMatrix)
    {
        REI_PROFILE_SCOPE(profiling::markers::OBJECT_DATA.Id);
        const auto [location, firstUse] = _modelLocations.try_emplace(shader.GetProgramRevision(), -1);
        if (firstUse)
        {
            location->second = shader.GetLocation("_Model");
            shader.SetViewMatrices(_camera.GetProjectionMatrix(), _camera.GetViewMatrix(), modelMatrix);
            return;
        }

        const Shader::UniformBatch uniforms(shader);
        const profiling::UniformPhaseScope phase(profiling::UniformPhase::Object);
        shader.SetMatrix4f(location->second, modelMatrix);
    }
}
