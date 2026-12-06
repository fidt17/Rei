#pragma once
#include "glm/mat4x4.hpp"
#include <span>
#include <vector>

namespace rei::render
{
    class FrameModelMatrices;
    class Mesh;

    struct ShadowCaster
    {
        std::span<const Mesh> Meshes;
        glm::mat4 ModelMatrix;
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
