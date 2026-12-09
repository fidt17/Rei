#include "pch.h"
#include "GeometryMeshBatches.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"
#include "Modules/Render/Modules/Lighting/LightingRenderModule.h"
#include <algorithm>
#include <unordered_map>

namespace rei::render
{
    namespace
    {
        // Drawing pairs separately cut shader switches and gave the best Release frame times on tested scenes.
        constexpr size_t MIN_MESH_BATCH_SIZE = 3;

        constexpr size_t NO_BATCH = static_cast<size_t>(-1);

        struct GroupKey
        {
            const Model* Geometry;
            const Material* MaterialInstance;
            LightShaderBindings::ObjectLights Lights;

            bool operator==(const GroupKey& other) const
            {
                return Geometry == other.Geometry && MaterialInstance == other.MaterialInstance
                    && std::ranges::equal(Lights.Point, other.Lights.Point)
                    && std::ranges::equal(Lights.Spot, other.Lights.Spot);
            }
        };

        struct GroupKeyHash
        {
            size_t operator()(const GroupKey& key) const
            {
                size_t result = std::hash<const Model*>{}(key.Geometry);
                const auto combine = [&](const size_t value)
                {
                    result ^= value + 0x9e3779b9u + (result << 6) + (result >> 2);
                };
                combine(std::hash<const Material*>{}(key.MaterialInstance));
                combine(key.Lights.Point.size());
                for (const auto light : key.Lights.Point) combine(std::hash<u64>{}(light));
                combine(key.Lights.Spot.size());
                for (const auto light : key.Lights.Spot) combine(std::hash<u64>{}(light));
                return result;
            }
        };
    }

    void GeometryMeshBatches::Build(const std::span<const FrameMesh> meshes, const GeometrySortingRange range, const bool lightingOnly)
    {
        REI_PROFILE_SCOPE(profiling::markers::GEOMETRY_MESH_BATCHING.Id);
        _batchByMesh.assign(meshes.size(), NO_BATCH);
        GroupCompatibleMeshes(meshes, range);
        PrepareBatches(meshes, lightingOnly);
    }

    bool GeometryMeshBatches::CanReorder(const Material& material)
    {
        return material.UseDepth() && material.GetShader().GetBlendMode() != ShaderBlendMode::Alpha;
    }

    void GeometryMeshBatches::GroupCompatibleMeshes(const std::span<const FrameMesh> meshes, const GeometrySortingRange range)
    {
        std::unordered_map<GroupKey, size_t, GroupKeyHash> groupsByKey;
        i32 sortingOrder = 0;
        for (size_t index = 0; index < meshes.size(); ++index)
        {
            const auto& mesh = meshes[index];
            const auto& material = mesh.DrawMaterial;
            const auto order = material.GetSortingOrder();
            if (!range.Contains(order)) continue;

            const bool canReorder = CanReorder(material);
            if (order != sortingOrder || !canReorder) groupsByKey.clear();
            sortingOrder = order;
            if (!canReorder || mesh.Entity == ecs::NULL_ENTITY || mesh.ModelAsset.GetMeshes().size() != 1
                || !material.SupportsMeshInstancing()) continue;

            const auto lights = _lighting.SelectLights(material.GetShader(), mesh.ModelAsset.GetBounds(), mesh.ModelMatrix, mesh.Entity);
            const auto [entry, firstUse] = groupsByKey.try_emplace({&mesh.ModelAsset, &material, lights}, _groups.size());
            if (firstUse) _groups.push_back({{}, lights});
            _groups[entry->second].Members.push_back(index);
        }
    }

    void GeometryMeshBatches::PrepareBatches(const std::span<const FrameMesh> meshes, const bool lightingOnly)
    {
        for (const auto& group : _groups)
        {
            if (group.Members.size() < MIN_MESH_BATCH_SIZE) continue;
            const auto firstIndex = group.Members.front();
            const auto& first = meshes[firstIndex];
            const auto& shader = first.DrawMaterial.GetShader();
            const auto* program = (lightingOnly ? shader.GetLightingOnlyVariant() : shader).GetMeshInstancedVariant();
            if (program == nullptr) continue;

            const auto& geometry = first.ModelAsset.GetMeshes().front();
            const auto offset = _instanceMatrices.Add(geometry, first.ModelMatrix);
            _batchByMesh[firstIndex] = _batches.size();
            for (const auto index : std::span(group.Members).subspan(1))
            {
                _instanceMatrices.Add(geometry, meshes[index].ModelMatrix);
                _batchByMesh[index] = _batches.size();
            }
            _batches.push_back({firstIndex, group.Members, offset, *program, group.Lights});
        }
    }

    const GeometryMeshBatches::Batch* GeometryMeshBatches::FindBatch(const size_t meshIndex) const
    {
        const auto batchIndex = _batchByMesh[meshIndex];
        return batchIndex == NO_BATCH ? nullptr : &_batches[batchIndex];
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
        _groups.clear();
        _batches.clear();
        _instanceMatrices.Clear();
    }
}
