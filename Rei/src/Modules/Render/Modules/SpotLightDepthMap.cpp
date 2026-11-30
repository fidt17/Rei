#include "pch.h"
#include "SpotLightDepthMap.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "DepthPassMeshes.h"
#include "Modules/Render/Lighting/LightUtility.h"
#include "Modules/Render/Shaders/ShaderUtility.h"
#include "rei_behaviours/render/light/SpotLight.h"

namespace
{
    constexpr i32 MAP_SIZE = 1024;
    constexpr f32 DEPTH_SLOPE_FACTOR = 1.5f;

    constexpr auto DEPTH_VERTEX = R"(#version 330 core
        layout(location = 0) in vec3 position;
        uniform mat4 modelToLightClip;

        void main()
        {
            gl_Position = modelToLightClip * vec4(position, 1.0);
        }
    )";

    constexpr auto DEPTH_FRAGMENT = R"(#version 330 core
        void main() {}
    )";

}

bool rei::render::SpotLightDepthMap::Initialize()
{
    if (_initialized) return _framebuffer != 0;
    _initialized = true;

    _program = ShaderUtility{}.CreateShaderProgram(DEPTH_VERTEX, DEPTH_FRAGMENT);
    if (_program == 0) return false;
    _modelToLightClipLocation = glGetUniformLocation(_program, "modelToLightClip");

    i32 previousTexture;
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &previousTexture);
    glGenTextures(1, &_texture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, _texture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, MAP_SIZE, MAP_SIZE, MAX_LIGHTS, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D_ARRAY, previousTexture);

    glGenFramebuffers(1, &_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, _texture, 0, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status == GL_FRAMEBUFFER_COMPLETE)
    {
        glGenSamplers(1, &_comparisonSampler);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glSamplerParameteri(_comparisonSampler, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        return true;
    }

    LOG_ERROR("Spot light depth framebuffer is incomplete ({})", status)
    Dispose();
    return false;
}

i32 rei::render::SpotLightDepthMap::FindLayer(const ecs::Entity light) const
{
    for (i32 layer = 0; layer < _layerCount; ++layer)
    {
        if (_projections[layer].Light == light) return layer;
    }
    return -1;
}

void rei::render::SpotLightDepthMap::UpdateProjections(const bool requireShadowCaster)
{
    _layerCount = 0;
    const auto limit = requireShadowCaster ? MAX_LIGHTS : 1;
    ECS_WORLD(GetInternalWorld());
    const auto lights = FILTER(SpotLight, ActiveTag);
    FOR(e, lights)
    {
        const auto& light = GET(e, SpotLight);
        if (!light.IsEnabled() || light.GetRange() <= NEAR_CLIP || light.GetOuterAngle() <= 0) continue;
        if (requireShadowCaster && (!light.GetCastShadows() || light.GetStrength() <= 0)) continue;

        const auto position = glm::vec3(light.GetTransform().GetWorldPosition());
        const auto rotation = light_utility::WorldRotation(light.GetTransform());
        const auto forward = rotation * glm::vec3(0, 0, 1);
        const auto up = rotation * glm::vec3(0, 1, 0);
        const auto range = light.GetRange();
        const auto projection = glm::perspective(glm::radians(light.GetOuterAngle()), 1.0f, NEAR_CLIP, range);
        _projections[_layerCount++] = {e, projection * glm::lookAt(position, position + forward, up), range, 1.0f / projection[0][0]};
        if (_layerCount == limit) break;
    }
}

bool rei::render::SpotLightDepthMap::Render(const bool requireShadowCaster)
{
    UpdateProjections(requireShadowCaster);
    if (_layerCount == 0 || !Initialize()) return false;

    REI_PROFILE_SCOPE(profiling::markers::GEOMETRY.Id);
    i32 viewport[4];
    glGetIntegerv(GL_VIEWPORT, viewport);
    const auto depthTest = glIsEnabled(GL_DEPTH_TEST);
    GLboolean depthWrite;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
    const auto polygonOffsetEnabled = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    f32 previousOffsetFactor;
    f32 previousOffsetUnits;
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &previousOffsetFactor);
    glGetFloatv(GL_POLYGON_OFFSET_UNITS, &previousOffsetUnits);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(DEPTH_SLOPE_FACTOR, 0.0f);
    glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);
    glViewport(0, 0, MAP_SIZE, MAP_SIZE);
    constexpr f32 emptyDepth = 1.0f;
    glUseProgram(_program);

    for (i32 layer = 0; layer < _layerCount; ++layer)
    {
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, _texture, 0, layer);
        glClearBufferfv(GL_DEPTH, 0, &emptyDepth);
        DrawDepthPassMeshes([&](const glm::mat4& model)
        {
            const auto modelToLightClip = _projections[layer].WorldToLightClip * model;
            glUniformMatrix4fv(_modelToLightClipLocation, 1, GL_FALSE, &modelToLightClip[0][0]);
        });
    }

    glPolygonOffset(previousOffsetFactor, previousOffsetUnits);
    if (!polygonOffsetEnabled) glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    if (!depthTest) glDisable(GL_DEPTH_TEST);
    glDepthMask(depthWrite);
    glUseProgram(0);
    Shader::InvalidateProgramBinding();
    return true;
}

void rei::render::SpotLightDepthMap::Dispose()
{
    glDeleteFramebuffers(1, &_framebuffer);
    glDeleteTextures(1, &_texture);
    glDeleteProgram(_program);
    glDeleteSamplers(1, &_comparisonSampler);
    _framebuffer = _texture = _program = _comparisonSampler = 0;
}
