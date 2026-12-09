#include "pch.h"
#include "SsaoBlurPass.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Shaders/Shader.h"
#include "SsaoRasterScope.h"

namespace rei::render
{
    bool SsaoBlurPass::Render(const u32 maskTexture, const u32 depthTexture, const u32 normalTexture, const CameraModule& camera)
    {
        REI_PROFILE_SCOPE(profiling::markers::SSAO_BLUR.Id);
        const auto width = camera.GetWidth();
        const auto height = camera.GetHeight();
        if (maskTexture == 0 || depthTexture == 0 || normalTexture == 0 || width <= 0 || height <= 0) return false;
        if (!_shader.IsLoaded()) _shader = GetAssetManager().GetOptionalById<Shader>(REI_SHADER_SSAO_BLUR_ASSET_ID);
        const auto* shader = _shader.Get();
        if (shader == nullptr) return false;

        const SsaoRasterScope rasterScope;
        if (!_horizontal.Bind(width, height)) return false;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, depthTexture);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, normalTexture);
        glActiveTexture(GL_TEXTURE2);

        const Shader::UniformBatch uniforms(*shader, true, Shader::UniformBatch::UploadPolicy::Changed);
        shader->SetInt("_Depth", 0);
        shader->SetInt("_Normals", 1);
        shader->SetInt("_Mask", 2);
        shader->SetMatrix4f("_InverseProjection", glm::inverse(camera.GetProjectionMatrix()));
        Draw(*shader, maskTexture, true);
        if (!_filtered.Bind(width, height)) return false;
        Draw(*shader, _horizontal.GetTexture(), false);
        return true;
    }

    void SsaoBlurPass::Draw(const Shader& shader, const u32 source, const bool horizontal) const
    {
        shader.SetInt("_Horizontal", horizontal);
        glBindTexture(GL_TEXTURE_2D, source);
        _quad.Render();
    }

    void SsaoBlurPass::Dispose()
    {
        _horizontal.Dispose();
        _filtered.Dispose();
        _shader = assets::AssetRef<Shader>{};
    }
}
