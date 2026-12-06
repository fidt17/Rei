#pragma once
#include "glm/mat4x4.hpp"
#include <functional>
#include <span>
#include <vector>

namespace rei::math { class Bounds; }

namespace rei::render
{
    struct FrameMesh;
    class Mesh;

    struct ShadowCaster
    {
        std::span<const Mesh> Meshes;
        glm::mat4 ModelMatrix;
        std::reference_wrapper<const math::Bounds> LocalBounds;
    };

    class ShadowCasterList
    {
    public:
        std::span<const ShadowCaster> Collect(std::span<const FrameMesh> meshes);
        void Clear() { _casters.clear(); }

    private:
        std::vector<ShadowCaster> _casters;
    };
}
