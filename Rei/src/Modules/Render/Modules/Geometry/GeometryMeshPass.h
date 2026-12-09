#pragma once

#include "GeometryDrawList.h"

namespace rei::render
{
    class GeometryDrawState;
    class Material;

    class GeometryMeshPass
    {
    public:
        explicit GeometryMeshPass(const LightingRenderModule& lighting) : _batches(lighting) {}

        void Render(std::span<const FrameMesh> meshes, GeometrySortingRange range, const glm::mat4& view, GeometryDrawState& drawState, bool lightingOnly);
        void RenderWithOverrideMaterial(std::span<const FrameMesh> meshes, const Material& material, GeometrySortingRange range,
            GeometryDrawState& drawState) const;

    private:
        static void RenderBatch(const FrameMesh& first, const GeometryMeshBatches::Batch& batch, GeometryDrawState& drawState);
        static size_t RenderMesh(const FrameMesh& object, const Material& material, const Shader& shader, GeometryDrawState& drawState);

        GeometryMeshBatches _batches;
        GeometryDrawList _draws;
    };
}
