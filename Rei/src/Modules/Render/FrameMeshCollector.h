#pragma once

#include "Ecs/Entity.h"
#include "glm/mat4x4.hpp"
#include <span>
#include <vector>

namespace rei::render
{
    class FrameModelMatrices;
    class Material;
    class Model;

    struct FrameMesh
    {
        ecs::Entity Entity;
        const Model& ModelAsset;
        const Material& DrawMaterial;
        glm::mat4 ModelMatrix;
    };

    class FrameMeshCollector
    {
    public:
        std::span<const FrameMesh> Collect(FrameModelMatrices& matrices);
        void Clear() { _meshes.clear(); }

    private:
        std::vector<FrameMesh> _meshes;
    };
}
