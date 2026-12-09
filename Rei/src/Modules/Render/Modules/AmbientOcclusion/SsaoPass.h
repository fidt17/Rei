#pragma once

#include "Common/Primitives.h"
#include "Modules/Assets/Core/AssetRef.h"
#include "Modules/Render/Mesh/VertexObjects/QuadVertexData.h"
#include "SsaoMaskTarget.h"

namespace rei::render
{
    class CameraModule;
    class Shader;

    class SsaoPass
    {
    public:
        bool Render(u32 depthTexture, u32 normalTexture, const CameraModule& camera);
        u32 GetTexture() const { return _target.GetTexture(); }
        void Dispose();

    private:
        assets::AssetRef<Shader> _shader;
        QuadVertexData _quad;
        SsaoMaskTarget _target;
    };
}
