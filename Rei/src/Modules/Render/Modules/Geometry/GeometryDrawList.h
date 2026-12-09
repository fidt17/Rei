#pragma once

#include "GeometryMeshBatches.h"

namespace rei::render
{
    class GeometryDrawList
    {
    public:
        struct Command
        {
            size_t MeshIndex;
            const GeometryMeshBatches::Batch* Batch;
            f32 Depth;
        };

        std::span<const Command> Build(std::span<const FrameMesh> meshes, GeometrySortingRange range, const glm::mat4& view,
            const GeometryMeshBatches& batches);

    private:
        void SortOpaqueCommands(size_t first);

        std::vector<Command> _commands;
    };
}
