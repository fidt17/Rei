#pragma once

#include "Common/Primitives.h"
#include "Modules/Assets/Core/AssetRef.h"
#include <span>

namespace rei::render
{
    class CameraModule;
    class Material;
    class Shader;
    struct FrameMesh;

    class DepthNormalsPass
    {
    public:
        DepthNormalsPass() = default;
        ~DepthNormalsPass();
        DepthNormalsPass(const DepthNormalsPass&) = delete;
        DepthNormalsPass& operator=(const DepthNormalsPass&) = delete;

        static bool Includes(const Material& material);
        bool Render(std::span<const FrameMesh> meshes, const CameraModule& camera);
        void Dispose();

        u32 GetDepthTexture() const { return _depth; }
        u32 GetNormalTexture() const { return _normals; }

    private:
        bool Resize(i32 width, i32 height);
        void ReleaseTarget();
        void Draw(std::span<const FrameMesh> meshes, const CameraModule& camera, const Shader& shader) const;

        assets::AssetRef<Shader> _shader;
        u32 _framebuffer = 0;
        u32 _depth = 0;
        u32 _normals = 0;
        i32 _width = 0;
        i32 _height = 0;
    };
}
