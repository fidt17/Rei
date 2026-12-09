#include "pch.h"
#include "DepthNormalsPreview.h"

#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Render/Shaders/Shader.h"

namespace rei::render
{
    void DepthNormalsPreview::Render(const u32 texture, const glm::mat4& projection, const bool showNormals)
    {
        if (!_shader.IsLoaded()) _shader = GetAssetManager().GetOptionalById<Shader>(REI_SHADER_DEPTH_NORMALS_PREVIEW_ASSET_ID);
        const auto* shader = _shader.Get();
        if (shader == nullptr) return;

        const auto depthTest = glIsEnabled(GL_DEPTH_TEST);
        const auto stencilTest = glIsEnabled(GL_STENCIL_TEST);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        shader->SetInt("_Buffer", 0);
        shader->SetInt("_ShowNormals", showNormals);
        if (!showNormals) shader->SetMatrix4f("_InverseProjection", glm::inverse(projection));

        i32 activeTexture = 0;
        i32 previousTexture = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
        glBindTexture(GL_TEXTURE_2D, texture);
        _quad.Render();
        glBindTexture(GL_TEXTURE_2D, previousTexture);
        glActiveTexture(activeTexture);

        if (depthTest) glEnable(GL_DEPTH_TEST);
        if (stencilTest) glEnable(GL_STENCIL_TEST);
    }
}
