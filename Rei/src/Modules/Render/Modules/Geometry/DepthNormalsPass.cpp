#include "pch.h"
#include "DepthNormalsPass.h"

#include "Common/Math/ClipVolume.h"
#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Assets/Core/AssetIds.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"
#include "Modules/Render/Modules/CameraModule.h"
#include "glad/glad.h"

namespace
{
    class DepthNormalsRasterScope
    {
    public:
        DepthNormalsRasterScope()
        {
            glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &_framebuffer);
            glGetIntegerv(GL_VIEWPORT, _viewport);
            glGetIntegerv(GL_ACTIVE_TEXTURE, &_activeTexture);
            glGetIntegerv(GL_DEPTH_FUNC, &_depthFunction);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &_depthWrite);
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glDisable(GL_STENCIL_TEST);
        }

        ~DepthNormalsRasterScope()
        {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
            glViewport(_viewport[0], _viewport[1], _viewport[2], _viewport[3]);
            glActiveTexture(_activeTexture);
            glDepthFunc(_depthFunction);
            glDepthMask(_depthWrite);
            if (!_depthTest) glDisable(GL_DEPTH_TEST);
            if (_blend) glEnable(GL_BLEND);
            if (_stencil) glEnable(GL_STENCIL_TEST);
        }

    private:
        i32 _framebuffer = 0;
        i32 _viewport[4]{};
        i32 _activeTexture = GL_TEXTURE0;
        i32 _depthFunction = GL_LESS;
        GLboolean _depthWrite = GL_TRUE;
        GLboolean _depthTest = glIsEnabled(GL_DEPTH_TEST);
        GLboolean _blend = glIsEnabled(GL_BLEND);
        GLboolean _stencil = glIsEnabled(GL_STENCIL_TEST);
    };

    void AttachTexture(u32& texture, const GLenum attachment, const GLint internalFormat,
        const GLenum format, const GLenum type, const i32 width, const i32 height)
    {
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, type, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, attachment, GL_TEXTURE_2D, texture, 0);
    }
}

namespace rei::render
{
    DepthNormalsPass::~DepthNormalsPass() { Dispose(); }

    bool DepthNormalsPass::Render(const std::span<const FrameMesh> meshes, const CameraModule& camera)
    {
        REI_PROFILE_SCOPE(profiling::markers::DEPTH_PREVIEW_GEOMETRY.Id);
        if (camera.GetWidth() <= 0 || camera.GetHeight() <= 0) return false;
        if (!_shader.IsLoaded()) _shader = GetAssetManager().GetOptionalById<Shader>(REI_SHADER_DEPTH_NORMALS_ASSET_ID);
        const auto* shader = _shader.Get();
        if (shader == nullptr) return false;

        const DepthNormalsRasterScope rasterScope;
        if (!Resize(camera.GetWidth(), camera.GetHeight())) return false;

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
        glViewport(0, 0, _width, _height);
        constexpr f32 clearNormals[4]{};
        constexpr f32 clearDepth = 1.0f;
        glClearBufferfv(GL_COLOR, 0, clearNormals);
        glClearBufferfv(GL_DEPTH, 0, &clearDepth);
        Draw(meshes, camera, *shader);
        return true;
    }

    bool DepthNormalsPass::Includes(const Material& material)
    {
        return material.UseDepth() && material.GetSortingOrder() < SORTING_ORDER_POST_PROCESSING
            && material.GetShader().GetBlendMode() != ShaderBlendMode::Alpha;
    }

    void DepthNormalsPass::Draw(const std::span<const FrameMesh> meshes, const CameraModule& camera, const Shader& shader) const
    {
        const auto& view = camera.GetViewMatrix();
        const auto& projection = camera.GetProjectionMatrix();
        const auto worldToClip = projection * view;
        for (const auto& mesh : meshes)
        {
            const auto& material = mesh.DrawMaterial;
            if (!Includes(material)) continue;
            if (!math::IntersectsClipVolume(mesh.ModelAsset.GetBounds(), worldToClip * mesh.ModelMatrix)) continue;

            const bool cutout = material.GetShader().GetBlendMode() == ShaderBlendMode::Cutout;
            if (cutout) material.Use(shader);
            shader.SetInt("_ClipAlpha", cutout);
            shader.SetViewMatrices(projection, view, mesh.ModelMatrix);
            for (const auto& submesh : mesh.ModelAsset.GetMeshes()) submesh.Render();
        }
    }

    bool DepthNormalsPass::Resize(const i32 width, const i32 height)
    {
        if (_framebuffer != 0 && width == _width && height == _height) return true;
        ReleaseTarget();

        i32 previousTexture = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
        glGenFramebuffers(1, &_framebuffer);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _framebuffer);
        AttachTexture(_depth, GL_DEPTH_ATTACHMENT, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, width, height);
        AttachTexture(_normals, GL_COLOR_ATTACHMENT0, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, width, height);
        glBindTexture(GL_TEXTURE_2D, previousTexture);

        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        {
            LOG_ERROR("Camera depth and normals framebuffer is incomplete")
            ReleaseTarget();
            return false;
        }

        _width = width;
        _height = height;
        return true;
    }

    void DepthNormalsPass::ReleaseTarget()
    {
        if (_framebuffer == 0) return;
        glDeleteFramebuffers(1, &_framebuffer);
        glDeleteTextures(1, &_depth);
        glDeleteTextures(1, &_normals);
        _framebuffer = _depth = _normals = 0;
        _width = _height = 0;
    }

    void DepthNormalsPass::Dispose()
    {
        ReleaseTarget();
        _shader = assets::AssetRef<Shader>{};
    }
}
