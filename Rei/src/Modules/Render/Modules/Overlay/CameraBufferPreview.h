#pragma once

#include "Modules/Assets/Core/AssetRef.h"
#include "Modules/Render/Mesh/VertexObjects/QuadVertexData.h"
#include "glm/mat4x4.hpp"
#include "Modules/Render/RenderScenario/RenderMode.h"

namespace rei::render
{
    class Shader;

    class CameraBufferPreview
    {
    public:
        void Render(u32 texture, const glm::mat4& projection, RenderMode mode);

    private:
        assets::AssetRef<Shader> _shader;
        QuadVertexData _quad;
    };
}
