#include "pch.h"
#include "SpotLightDepthPreview.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Engine/Engine.h"
#include "Modules/Components/ActiveTag.h"
#include "Modules/Render/Lighting/LightUtility.h"
#include "Modules/Render/RenderTransform.h"
#include "Modules/Render/Shaders/ShaderUtility.h"
#include "rei_behaviours/render/MeshRenderer.h"
#include "rei_behaviours/render/light/SpotLight.h"

namespace
{
    constexpr i32 MAP_SIZE = 1024;
    constexpr f32 NEAR_CLIP = 0.10f;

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

    constexpr auto PREVIEW_VERTEX = R"(#version 330 core
        out vec2 uv;

        void main()
        {
            uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
            gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
        }
    )";

    constexpr auto PREVIEW_FRAGMENT = R"(#version 330 core
        in vec2 uv;
        out vec4 color;
        uniform sampler2D depthMap;
        uniform float nearClip;
        uniform float farClip;

        void main()
        {
            float depth = texture(depthMap, uv).r;
            float linearDepth = nearClip / mix(farClip, nearClip, depth);
            color = vec4(vec3(linearDepth), 1.0);
        }
    )";
}

bool rei::render::SpotLightDepthPreview::Initialize()
{
    if (_initialized) return _framebuffer != 0;
    _initialized = true;

    const ShaderUtility shaders;
    _depthProgram = shaders.CreateShaderProgram(DEPTH_VERTEX, DEPTH_FRAGMENT);
    _previewProgram = shaders.CreateShaderProgram(PREVIEW_VERTEX, PREVIEW_FRAGMENT);
    if (_depthProgram == 0 || _previewProgram == 0) return false;

    _modelToLightClipLocation = glGetUniformLocation(_depthProgram, "modelToLightClip");
    _nearClipLocation = glGetUniformLocation(_previewProgram, "nearClip");
    _farClipLocation = glGetUniformLocation(_previewProgram, "farClip");
    glGenVertexArrays(1, &_previewVao);
    glGenTextures(1, &_depthTexture);
    glBindTexture(GL_TEXTURE_2D, _depthTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, MAP_SIZE, MAP_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, _depthTexture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const auto status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status == GL_FRAMEBUFFER_COMPLETE) return true;

    LOG_ERROR("Spot light depth framebuffer is incomplete ({})", status)
    Dispose();
    return false;
}

void rei::render::SpotLightDepthPreview::Render()
{
    REI_PROFILE_SCOPE(rei::profiling::markers::GEOMETRY.Id);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    constexpr f32 background[] = {0.025f, 0.025f, 0.025f, 1.0f};
    glClearBufferfv(GL_COLOR, 0, background);

    ECS_WORLD(GetInternalWorld());
    const auto lights = FILTER(SpotLight, ActiveTag);
    const SpotLight* light = nullptr;
    FOR(e, lights)
    {
        const auto& candidate = GET(e, SpotLight);
        if (!candidate.IsEnabled() || candidate.GetRange() <= NEAR_CLIP || candidate.GetOuterAngle() <= 0) continue;
        light = &candidate;
        break;
    }
    if (!light) return;

    const auto position = glm::vec3(light->GetTransform().GetWorldPosition());
    const auto rotation = light_utility::WorldRotation(light->GetTransform());
    const auto forward = rotation * glm::vec3(0, 0, 1);
    const auto up = rotation * glm::vec3(0, 1, 0);
    const auto farClip = light->GetRange();
    const auto lightProjection = glm::perspective(glm::radians(light->GetOuterAngle()), 1.0f, NEAR_CLIP, farClip);
    const auto worldToLightClip = lightProjection * glm::lookAt(position, position + forward, up);

    i32 viewport[4];
    i32 activeTexture;
    i32 previousTexture;
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    if (Initialize())
    {
        const auto depthTest = glIsEnabled(GL_DEPTH_TEST);
        const auto stencilTest = glIsEnabled(GL_STENCIL_TEST);
        GLboolean depthWrite;
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
        glDisable(GL_STENCIL_TEST);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, _framebuffer);
        glViewport(0, 0, MAP_SIZE, MAP_SIZE);
        constexpr f32 emptyDepth = 1.0f;
        glClearBufferfv(GL_DEPTH, 0, &emptyDepth);
        glUseProgram(_depthProgram);

        const auto renderers = FILTER(MeshRenderer, ActiveTag);
        FOR(e, renderers)
        {
            auto& renderer = GET(e, MeshRenderer);
            auto& model = renderer.GetModel();
            if (!renderer.IsEnabled() || !model.IsLoaded() || !renderer.GetRenderMaterial().UseDepth()) continue;
            const auto modelToLightClip = worldToLightClip * GetRenderModelMatrix(renderer.GetTransform());
            glUniformMatrix4fv(_modelToLightClipLocation, 1, GL_FALSE, &modelToLightClip[0][0]);
            for (const auto& mesh : model->GetMeshes()) mesh.Render();
        }

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const auto size = std::min(viewport[2], viewport[3]);
        glViewport(viewport[0] + (viewport[2] - size) / 2, viewport[1] + (viewport[3] - size) / 2, size, size);
        glDisable(GL_DEPTH_TEST);
        glUseProgram(_previewProgram);
        glUniform1f(_nearClipLocation, NEAR_CLIP);
        glUniform1f(_farClipLocation, farClip);
        glBindTexture(GL_TEXTURE_2D, _depthTexture);
        glBindVertexArray(_previewVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glUseProgram(0);
        Shader::InvalidateProgramBinding();
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        if (depthTest) glEnable(GL_DEPTH_TEST);
        if (stencilTest) glEnable(GL_STENCIL_TEST);
        glDepthMask(depthWrite);
    }
    glBindTexture(GL_TEXTURE_2D, previousTexture);
    glActiveTexture(activeTexture);
}

void rei::render::SpotLightDepthPreview::Dispose()
{
    glDeleteFramebuffers(1, &_framebuffer);
    glDeleteTextures(1, &_depthTexture);
    glDeleteVertexArrays(1, &_previewVao);
    glDeleteProgram(_depthProgram);
    glDeleteProgram(_previewProgram);
    _framebuffer = _depthTexture = _previewVao = _depthProgram = _previewProgram = 0;
}
