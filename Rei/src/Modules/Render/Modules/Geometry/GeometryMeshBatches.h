#pragma once

#include "GeometrySortingRange.h"
#include "Modules/Render/Batching/MeshBatchBuilder.h"
#include "Modules/Render/Modules/Lighting/LightShaderBindings.h"
#include <span>
#include <vector>

namespace rei::render
{
    struct FrameMesh;
    class LightingRenderModule;
    class Shader;

    class GeometryMeshBatches
    {
    public:
        struct Batch
        {
            size_t FirstMesh;
            size_t Count;
            size_t MatrixOffset;
            const Shader& Program;
            LightShaderBindings::ObjectLights Lights;
        };

        explicit GeometryMeshBatches(const LightingRenderModule& lighting) : _lighting(lighting) {}

        std::span<const Batch> Build(std::span<const FrameMesh> meshes, GeometrySortingRange range);
        void UploadMatrices() const;
        void Clear();

    private:
        size_t BuildNextBatch(std::span<const FrameMesh> meshes, size_t first, GeometrySortingRange range);
        size_t CountCompatibleMeshes(std::span<const FrameMesh> meshes, const Shader& shader, const LightShaderBindings::ObjectLights& firstLights) const;

        const LightingRenderModule& _lighting;
        MeshBatchBuilder _instanceMatrices;
        std::vector<Batch> _batches;
    };
}
