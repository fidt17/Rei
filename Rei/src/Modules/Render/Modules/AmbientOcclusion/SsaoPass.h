#pragma once

#include "Common/Primitives.h"
#include "Modules/Assets/Core/AssetRef.h"
#include "Modules/Render/Mesh/VertexObjects/QuadVertexData.h"

namespace rei::render
{
    class CameraModule;
    class Shader;

    class SsaoPass
    {
    public:
        SsaoPass() = default;
        ~SsaoPass();
        SsaoPass(const SsaoPass&) = delete;
        SsaoPass& operator=(const SsaoPass&) = delete;

        bool Render(u32 depthTexture, u32 normalTexture, const CameraModule& camera);
        u32 GetTexture() const { return _texture; }
        void Dispose();

    private:
        bool Resize(i32 width, i32 height);
        void ReleaseTarget();

        assets::AssetRef<Shader> _shader;
        QuadVertexData _quad;
        u32 _framebuffer = 0;
        u32 _texture = 0;
        i32 _width = 0;
        i32 _height = 0;
    };
}
