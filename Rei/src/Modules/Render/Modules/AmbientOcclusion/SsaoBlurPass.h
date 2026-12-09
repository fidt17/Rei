#pragma once

#include "Common/Primitives.h"
#include "Modules/Assets/Core/AssetRef.h"
#include "Modules/Render/Mesh/VertexObjects/QuadVertexData.h"
#include "SsaoMaskTarget.h"

namespace rei::render
{
    class CameraModule;
    class Shader;

    class SsaoBlurPass
    {
    public:
        bool Render(u32 maskTexture, u32 depthTexture, u32 normalTexture, const CameraModule& camera);
        u32 GetTexture() const { return _filtered.GetTexture(); }
        void Dispose();

    private:
        void Draw(const Shader& shader, u32 source, bool horizontal) const;

        assets::AssetRef<Shader> _shader;
        QuadVertexData _quad;
        SsaoMaskTarget _horizontal;
        SsaoMaskTarget _filtered;
    };
}
