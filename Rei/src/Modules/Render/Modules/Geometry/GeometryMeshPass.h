#pragma once

#include "GeometryMeshBatches.h"

namespace rei::render
{
    class GeometryDrawState;
    class Material;

    class GeometryMeshPass
    {
    public:
        explicit GeometryMeshPass(const LightingRenderModule& lighting) : _batches(lighting) {}

        void Render(std::span<const FrameMesh> meshes, GeometrySortingRange range, GeometryDrawState& drawState);
        void RenderWithOverrideMaterial(std::span<const FrameMesh> meshes, const Material& material, GeometrySortingRange range,
            GeometryDrawState& drawState) const;

    private:
        static void RenderBatch(const FrameMesh& first, const GeometryMeshBatches::Batch& batch, GeometryDrawState& drawState);
        static size_t RenderMesh(const FrameMesh& object, const Material& material, GeometryDrawState& drawState);

        GeometryMeshBatches _batches;
    };
}
