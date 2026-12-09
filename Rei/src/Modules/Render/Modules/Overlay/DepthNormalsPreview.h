#pragma once

#include "Modules/Assets/Core/AssetRef.h"
#include "Modules/Render/Mesh/VertexObjects/QuadVertexData.h"
#include "glm/mat4x4.hpp"

namespace rei::render
{
    class Shader;

    class DepthNormalsPreview
    {
    public:
        void Render(u32 texture, const glm::mat4& projection, bool showNormals);

    private:
        assets::AssetRef<Shader> _shader;
        QuadVertexData _quad;
    };
}
