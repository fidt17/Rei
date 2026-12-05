#include "pch.h"
#include "SpotLightDepthPreview.h"

#include "../Maps/SpotLightDepthMap.h"
#include "Modules/Render/Shaders/Shader.h"
#include "Modules/Render/Shaders/ShaderUtility.h"
#include "glad/glad.h"
#include <algorithm>

namespace
{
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
        uniform sampler2DArray depthMap;
        uniform float nearClip;
        uniform float farClip;

        void main()
        {
            float depth = texture(depthMap, vec3(uv, 0.0)).r;
            float linearDepth = nearClip / mix(farClip, nearClip, depth);
            color = vec4(vec3(linearDepth), 1.0);
        }
    )";
}

bool rei::render::SpotLightDepthPreview::Initialize()
{
    if (_initialized) return _program != 0;
    _initialized = true;

    _program = ShaderUtility{}.CreateShaderProgram(PREVIEW_VERTEX, PREVIEW_FRAGMENT);
    if (_program == 0) return false;
    _nearClipLocation = glGetUniformLocation(_program, "nearClip");
    _farClipLocation = glGetUniformLocation(_program, "farClip");
    glGenVertexArrays(1, &_vao);
    return true;
}

void rei::render::SpotLightDepthPreview::Render(const SpotLightDepthMap& map)
{
    if (!Initialize()) return;

    i32 viewport[4];
    i32 activeTexture;
    i32 previousTexture;
    glGetIntegerv(GL_VIEWPORT, viewport);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &previousTexture);
    const auto depthTest = glIsEnabled(GL_DEPTH_TEST);
    const auto stencilTest = glIsEnabled(GL_STENCIL_TEST);

    const auto size = std::min(viewport[2], viewport[3]);
    glViewport(viewport[0] + (viewport[2] - size) / 2, viewport[1] + (viewport[3] - size) / 2, size, size);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glUseProgram(_program);
    glUniform1f(_nearClipLocation, map.GetNearClip());
    glUniform1f(_farClipLocation, map.GetFarClip());
    glBindTexture(GL_TEXTURE_2D_ARRAY, map.GetTexture());
    glBindVertexArray(_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    if (depthTest) glEnable(GL_DEPTH_TEST);
    if (stencilTest) glEnable(GL_STENCIL_TEST);
    glBindTexture(GL_TEXTURE_2D_ARRAY, previousTexture);
    glActiveTexture(activeTexture);
    glUseProgram(0);
    Shader::InvalidateProgramBinding();
}

void rei::render::SpotLightDepthPreview::Dispose()
{
    glDeleteVertexArrays(1, &_vao);
    glDeleteProgram(_program);
    _vao = _program = 0;
}
