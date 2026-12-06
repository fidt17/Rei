#include "pch.h"
#include "SpotLightShadowMask.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "../Depth/ShadowCasterList.h"
#include "../Maps/SpotLightDepthMap.h"
#include "Modules/Render/Mesh/Mesh.h"
#include "Modules/Render/Shaders/Shader.h"
#include "Modules/Render/Shaders/ShaderGenerator.h"
#include "Modules/Render/Shaders/ShaderUtility.h"

namespace
{
    constexpr auto MASK_VERTEX = R"(#version 330 core
        layout(location = 0) in vec3 position;
        uniform mat4 modelToCameraClip;
        uniform mat4 modelToLightClip;
        out vec4 lightClip;

        void main()
        {
            vec4 vertex = vec4(position, 1.0);
            gl_Position = modelToCameraClip * vertex;
            lightClip = modelToLightClip * vertex;
        }
    )";

    constexpr auto MASK_FRAGMENT = R"(
        in vec4 lightClip;
        uniform sampler2DArrayShadow depthMap;
        uniform float coneSlope;
        uniform float lightRange;

        float Visibility()
        {
            if (lightClip.w <= 0.0) return 0.16;
            vec3 ndc = lightClip.xyz / lightClip.w;
            if (abs(ndc.z) > 1.0 || dot(ndc.xy, ndc.xy) > 1.0) return 0.16;

            vec3 fromLight = vec3(lightClip.xy * coneSlope, lightClip.w);
            if (dot(fromLight, fromLight) > lightRange * lightRange) return 0.16;

            return REI_FilterShadow(depthMap, ndc * 0.5 + 0.5, 0, 0.00008);
        }

        void main()
        {
            FragColor = vec4(vec3(Visibility()), 1.0);
        }
    )";
}

bool rei::render::SpotLightShadowMask::Initialize()
{
    if (_initialized) return _program != 0;
    _initialized = true;

    const auto fragmentSource = ShaderGenerator::GetInstance().ComposeFragmentSource(MASK_FRAGMENT);
    _program = ShaderUtility{}.CreateShaderProgram(MASK_VERTEX, fragmentSource.c_str());
    if (_program == 0) return false;
    _cameraMatrixLocation = glGetUniformLocation(_program, "modelToCameraClip");
    _lightMatrixLocation = glGetUniformLocation(_program, "modelToLightClip");
    _coneSlopeLocation = glGetUniformLocation(_program, "coneSlope");
    _rangeLocation = glGetUniformLocation(_program, "lightRange");
    return true;
}

void rei::render::SpotLightShadowMask::Render(const SpotLightDepthMap& map, const glm::mat4& worldToCameraClip, const std::span<const ShadowCaster> casters)
{
    if (!Initialize()) return;

    REI_PROFILE_SCOPE(profiling::markers::DEPTH_PREVIEW_GEOMETRY.Id);
    i32 activeTexture;
    i32 previousTexture;
    i32 previousSampler;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &previousTexture);
    glGetIntegeri_v(GL_SAMPLER_BINDING, 0, &previousSampler);
    const auto depthTest = glIsEnabled(GL_DEPTH_TEST);
    const auto stencilTest = glIsEnabled(GL_STENCIL_TEST);
    GLboolean depthWrite;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDepthMask(GL_TRUE);
    constexpr f32 emptyDepth = 1.0f;
    glClearBufferfv(GL_DEPTH, 0, &emptyDepth);
    glUseProgram(_program);
    glUniform1f(_coneSlopeLocation, map.GetConeSlope());
    glUniform1f(_rangeLocation, map.GetFarClip());
    glBindTexture(GL_TEXTURE_2D_ARRAY, map.GetTexture());
    glBindSampler(0, map.GetComparisonSampler());

    for (const auto& caster : casters)
    {
        const auto modelToCameraClip = worldToCameraClip * caster.ModelMatrix;
        const auto modelToLightClip = map.GetWorldToLightClip() * caster.ModelMatrix;
        glUniformMatrix4fv(_cameraMatrixLocation, 1, GL_FALSE, &modelToCameraClip[0][0]);
        glUniformMatrix4fv(_lightMatrixLocation, 1, GL_FALSE, &modelToLightClip[0][0]);
        for (const auto& mesh : caster.Meshes) mesh.Render();
    }

    if (!depthTest) glDisable(GL_DEPTH_TEST);
    if (stencilTest) glEnable(GL_STENCIL_TEST);
    glDepthMask(depthWrite);
    glBindTexture(GL_TEXTURE_2D_ARRAY, previousTexture);
    glBindSampler(0, previousSampler);
    glActiveTexture(activeTexture);
    glUseProgram(0);
    Shader::InvalidateProgramBinding();
}

void rei::render::SpotLightShadowMask::Dispose()
{
    glDeleteProgram(_program);
    _program = 0;
}
