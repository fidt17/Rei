#pragma once
#include "glm/mat4x4.hpp"
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace rei::math { class Bounds; }

namespace rei::render
{
    struct FrameMesh;
    class Material;
    class Mesh;

    struct ShadowCaster
    {
        std::span<const Mesh> Meshes;
        glm::mat4 ModelMatrix;
        std::reference_wrapper<const math::Bounds> LocalBounds;
        std::optional<std::reference_wrapper<const Material>> CutoutMaterial;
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
