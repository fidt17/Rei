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
    class Material;
    class Shader;

    class GeometryMeshBatches
    {
    public:
        struct Batch
        {
            size_t FirstMesh;
            std::span<const size_t> Members;
            size_t MatrixOffset;
            const Shader& Program;
            LightShaderBindings::ObjectLights Lights;
        };

        explicit GeometryMeshBatches(const LightingRenderModule& lighting) : _lighting(lighting) {}

        void Build(std::span<const FrameMesh> meshes, GeometrySortingRange range, bool lightingOnly = false);
        static bool CanReorder(const Material& material);
        const Batch* FindBatch(size_t meshIndex) const;
        size_t GetBatchCount() const { return _batches.size(); }
        void UploadMatrices() const;
        void Clear();

    private:
        struct MeshGroup
        {
            std::vector<size_t> Members;
            LightShaderBindings::ObjectLights Lights;
        };

        void GroupCompatibleMeshes(std::span<const FrameMesh> meshes, GeometrySortingRange range);
        void PrepareBatches(std::span<const FrameMesh> meshes, bool lightingOnly);

        const LightingRenderModule& _lighting;
        MeshBatchBuilder _instanceMatrices;
        std::vector<MeshGroup> _groups;
        std::vector<Batch> _batches;
        std::vector<size_t> _batchByMesh;
    };
}
