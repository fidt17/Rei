#include "pch.h"
#include "GeometryMeshBatches.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"
#include "Modules/Render/Modules/Lighting/LightingRenderModule.h"
#include <algorithm>

namespace rei::render
{
    namespace
    {
        // Drawing pairs separately cut shader switches and gave the best Release frame times on tested scenes.
        constexpr size_t MIN_MESH_BATCH_SIZE = 3;

        bool SharesModelAndMaterial(const FrameMesh& left, const FrameMesh& right)
        {
            return &left.ModelAsset == &right.ModelAsset && &left.DrawMaterial == &right.DrawMaterial;
        }
    }

    std::span<const GeometryMeshBatches::Batch> GeometryMeshBatches::Build(const std::span<const FrameMesh> meshes, const GeometrySortingRange range)
    {
        REI_PROFILE_SCOPE(profiling::markers::GEOMETRY_MESH_BATCHING.Id);
        for (size_t first = 0; first + 1 < meshes.size();)
        {
            const auto meshesConsidered = BuildNextBatch(meshes, first, range);
            first += meshesConsidered;
        }
        return _batches;
    }

    size_t GeometryMeshBatches::BuildNextBatch(const std::span<const FrameMesh> meshes, const size_t first, const GeometrySortingRange range)
    {
        const auto& object = meshes[first];
        if (!SharesModelAndMaterial(object, meshes[first + 1]) || !range.Contains(object.DrawMaterial.GetSortingOrder())) return 1;
        const auto& submeshes = object.ModelAsset.GetMeshes();
        if (submeshes.size() != 1 || !object.DrawMaterial.SupportsMeshInstancing()) return 1;

        const auto& shader = object.DrawMaterial.GetShader();
        const auto lights = _lighting.SelectLights(shader, object.ModelAsset.GetBounds(), object.ModelMatrix, object.Entity);
        const auto count = CountCompatibleMeshes(meshes.subspan(first), shader, lights);
        if (count < MIN_MESH_BATCH_SIZE) return count;
        const auto* variant = shader.GetMeshInstancedVariant();
        if (variant == nullptr) return count;

        const auto& mesh = submeshes.front();
        const auto offset = _instanceMatrices.Add(mesh, object.ModelMatrix);
        for (const auto& instance : meshes.subspan(first + 1, count - 1)) _instanceMatrices.Add(mesh, instance.ModelMatrix);
        _batches.push_back({first, count, offset, *variant, lights});
        return count;
    }

    size_t GeometryMeshBatches::CountCompatibleMeshes(const std::span<const FrameMesh> meshes, const Shader& shader,
        const LightShaderBindings::ObjectLights& firstLights) const
    {
        const auto& first = meshes.front();
        size_t count = 1;
        for (const auto& next : meshes.subspan(1))
        {
            if (!SharesModelAndMaterial(first, next)) break;
            const auto lights = _lighting.SelectLights(shader, next.ModelAsset.GetBounds(), next.ModelMatrix, next.Entity);
            if (!std::ranges::equal(firstLights.Point, lights.Point) || !std::ranges::equal(firstLights.Spot, lights.Spot)) break;
            ++count;
        }
        return count;
    }

    void GeometryMeshBatches::UploadMatrices() const
    {
        for (size_t index = 0; index < _instanceMatrices.Size(); ++index)
        {
            const auto group = _instanceMatrices.Get(index);
            group.Geometry.UploadInstances(group.Transforms);
        }
    }

    void GeometryMeshBatches::Clear()
    {
        _batches.clear();
        _instanceMatrices.Clear();
    }
}
