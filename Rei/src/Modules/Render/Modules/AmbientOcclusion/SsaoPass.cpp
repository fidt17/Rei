#include "pch.h"
#include "SsaoPass.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Shaders/Shader.h"
#include "SsaoRasterScope.h"

namespace rei::render
{
    bool SsaoPass::Render(const u32 depthTexture, const u32 normalTexture, const CameraModule& camera)
    {
        REI_PROFILE_SCOPE(profiling::markers::SSAO.Id);
        const auto width = camera.GetWidth();
        const auto height = camera.GetHeight();
        if (depthTexture == 0 || normalTexture == 0 || width <= 0 || height <= 0) return false;
        if (!_shader.IsLoaded()) _shader = GetAssetManager().GetOptionalById<Shader>(REI_SHADER_SSAO_ASSET_ID);
        const auto* shader = _shader.Get();
        if (shader == nullptr) return false;

        const SsaoRasterScope rasterScope;
        if (!_target.Bind(width, height)) return false;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, depthTexture);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, normalTexture);

        const auto& projection = camera.GetProjectionMatrix();
        const Shader::UniformBatch uniforms(*shader, true, Shader::UniformBatch::UploadPolicy::Changed);
        shader->SetInt("_Depth", 0);
        shader->SetInt("_Normals", 1);
        shader->SetMatrix4f("_CameraProjection", projection);
        shader->SetMatrix4f("_InverseProjection", glm::inverse(projection));
        _quad.Render();
        return true;
    }

    void SsaoPass::Dispose()
    {
        _target.Dispose();
        _shader = assets::AssetRef<Shader>{};
    }
}
