#pragma once
#include "glm/mat4x4.hpp"
#include <functional>
#include <span>
#include <vector>

namespace rei::math { class Bounds; }

namespace rei::render
{
    class FrameModelMatrices;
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
        explicit ShadowCasterList(FrameModelMatrices& modelMatrices) : _modelMatrices(modelMatrices) {}

        std::span<const ShadowCaster> GetOrCollect();
        void Clear();

    private:
        FrameModelMatrices& _modelMatrices;
        std::vector<ShadowCaster> _casters;
        bool _collected = false;
    };
}
