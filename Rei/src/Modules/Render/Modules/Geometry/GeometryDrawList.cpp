#include "pch.h"
#include "GeometryDrawList.h"

#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace rei::render
{
    namespace
    {
        f32 NearestDepth(const glm::vec4& viewZ, const FrameMesh& mesh)
        {
            const auto& bounds = mesh.ModelAsset.GetBounds();
            if (!bounds.IsValid()) return std::numeric_limits<f32>::infinity();

            // Only the view-space Z row is needed. Select the corner with the largest Z.
            const auto& model = mesh.ModelMatrix;
            const glm::vec3 axes{glm::dot(viewZ, model[0]), glm::dot(viewZ, model[1]), glm::dot(viewZ, model[2])};
            const glm::vec3 corner{
                axes.x >= 0 ? bounds.Max.x : bounds.Min.x,
                axes.y >= 0 ? bounds.Max.y : bounds.Min.y,
                axes.z >= 0 ? bounds.Max.z : bounds.Min.z
            };
            const auto depth = -(glm::dot(axes, corner) + glm::dot(viewZ, model[3]));
            return std::isfinite(depth) ? depth : std::numeric_limits<f32>::infinity();
        }

        f32 NearestBatchDepth(const glm::vec4& viewZ, const std::span<const FrameMesh> meshes,
            const GeometryMeshBatches::Batch& batch)
        {
            auto depth = std::numeric_limits<f32>::infinity();
            for (const auto index : batch.Members)
                depth = (std::min)(depth, NearestDepth(viewZ, meshes[index]));
            return depth;
        }
    }

    std::span<const GeometryDrawList::Command> GeometryDrawList::Build(const std::span<const FrameMesh> meshes,
        const GeometrySortingRange range, const glm::mat4& view, const GeometryMeshBatches& batches)
    {
        _commands.clear();
        const glm::vec4 viewZ{view[0][2], view[1][2], view[2][2], view[3][2]};
        size_t opaqueStart = 0;
        i32 sortingOrder = 0;
        for (size_t index = 0; index < meshes.size(); ++index)
        {
            const auto& mesh = meshes[index];
            const auto order = mesh.DrawMaterial.GetSortingOrder();
            if (!range.Contains(order)) continue;
            const auto* batch = batches.FindBatch(index);
            if (batch && index != batch->FirstMesh) continue;

            const bool canReorder = batch || GeometryMeshBatches::CanReorder(mesh.DrawMaterial);
            if (!canReorder || order != sortingOrder)
            {
                SortOpaqueCommands(opaqueStart);
                opaqueStart = _commands.size();
                sortingOrder = order;
            }

            if (canReorder)
            {
                const auto depth = batch ? NearestBatchDepth(viewZ, meshes, *batch) : NearestDepth(viewZ, mesh);
                _commands.push_back({index, batch, depth});
            }
            else
            {
                _commands.push_back({index, nullptr, 0});
                opaqueStart = _commands.size();
            }
        }
        SortOpaqueCommands(opaqueStart);
        return _commands;
    }

    void GeometryDrawList::SortOpaqueCommands(const size_t first)
    {
        if (_commands.size() - first < 2) return;
        std::sort(_commands.begin() + first, _commands.end(), [](const Command& left, const Command& right)
        {
            if (left.Depth == right.Depth) return left.MeshIndex < right.MeshIndex;
            return left.Depth < right.Depth;
        });
    }
}
