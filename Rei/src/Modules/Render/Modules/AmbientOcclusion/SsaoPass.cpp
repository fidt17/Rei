#include "pch.h"
#include "SsaoPass.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "Modules/Render/Shaders/Shader.h"
#include "glad/glad.h"

namespace
{
    class SsaoRasterScope
    {
    public:
        SsaoRasterScope()
        {
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &_framebuffer);
            glGetIntegerv(GL_VIEWPORT, _viewport);
            glGetIntegerv(GL_ACTIVE_TEXTURE, &_activeTexture);
            for (u32 unit = 0; unit < _textures.size(); ++unit)
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                glGetIntegerv(GL_TEXTURE_BINDING_2D, &_textures[unit]);
            }
            for (size_t i = 0; i < _states.size(); ++i)
            {
                _enabled[i] = glIsEnabled(_states[i]);
                if (_enabled[i]) glDisable(_states[i]);
            }
        }

        ~SsaoRasterScope()
        {
            for (size_t i = 0; i < _states.size(); ++i)
            {
                if (_enabled[i]) glEnable(_states[i]);
            }
            for (u32 unit = 0; unit < _textures.size(); ++unit)
            {
                glActiveTexture(GL_TEXTURE0 + unit);
                glBindTexture(GL_TEXTURE_2D, _textures[unit]);
            }
            glActiveTexture(_activeTexture);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
            glViewport(_viewport[0], _viewport[1], _viewport[2], _viewport[3]);
        }

    private:
        static constexpr std::array<GLenum, 4> _states{GL_BLEND, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST};
        std::array<GLboolean, _states.size()> _enabled{};
        std::array<i32, 2> _textures{};
        i32 _framebuffer = 0;
        i32 _viewport[4]{};
        i32 _activeTexture = GL_TEXTURE0;
    };
}

namespace rei::render
{
    SsaoPass::~SsaoPass() { Dispose(); }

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
        if (!Resize(width, height)) return false;

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
        glViewport(0, 0, width, height);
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

    bool SsaoPass::Resize(const i32 width, const i32 height)
    {
        if (_framebuffer != 0 && width == _width && height == _height) return true;
        ReleaseTarget();

        glGenFramebuffers(1, &_framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
        glGenTextures(1, &_texture);
        glBindTexture(GL_TEXTURE_2D, _texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, width, height, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _texture, 0);
        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            LOG_ERROR("SSAO framebuffer is incomplete")
            ReleaseTarget();
            return false;
        }

        _width = width;
        _height = height;
        return true;
    }

    void SsaoPass::ReleaseTarget()
    {
        if (_framebuffer == 0) return;
        glDeleteFramebuffers(1, &_framebuffer);
        glDeleteTextures(1, &_texture);
        _framebuffer = _texture = 0;
        _width = _height = 0;
    }

    void SsaoPass::Dispose()
    {
        ReleaseTarget();
        _shader = assets::AssetRef<Shader>{};
    }
}
