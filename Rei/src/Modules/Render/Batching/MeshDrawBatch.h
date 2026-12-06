#pragma once

#include "glm/mat4x4.hpp"
#include <span>

namespace rei::render
{
    class Mesh;

    struct MeshDrawBatch
    {
        const Mesh& Geometry;
        std::span<const glm::mat4> Transforms;
    };
}
