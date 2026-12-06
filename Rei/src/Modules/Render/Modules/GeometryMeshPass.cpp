#include "pch.h"
#include "GeometryRenderModule.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "Lighting/LightingRenderModule.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"
#include <algorithm>

namespace
{
    // Drawing pairs separately cut shader switches and gave the best Release frame times on tested scenes.
    constexpr size_t MIN_MESH_BATCH_SIZE = 3;

    bool SharesModelAndMaterial(const rei::render::FrameMesh& left, const rei::render::FrameMesh& right)
    {
        return &left.ModelAsset == &right.ModelAsset && &left.DrawMaterial == &right.DrawMaterial;
    }

    bool IsInPass(const rei::render::FrameMesh& object, const i32 minOrder, const i32 maxOrder)
    {
        const auto order = object.DrawMaterial.GetSortingOrder();
        return order >= minOrder && order <= maxOrder;
    }
}

size_t rei::render::GeometryRenderModule::CountCompatibleMeshes(const std::span<const FrameMesh> meshes,
    const Shader& shader, const LightShaderBindings::ObjectLights& firstLights) const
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

void rei::render::GeometryRenderModule::BuildMeshBatches(const std::span<const FrameMesh> meshes, const i32 minOrder, const i32 maxOrder)
{
    REI_PROFILE_SCOPE(profiling::markers::GEOMETRY_MESH_BATCHING.Id);
    for (size_t first = 0; first + 1 < meshes.size();)
    {
        const auto meshesConsidered = BuildNextMeshBatch(meshes, first, minOrder, maxOrder);
        first += meshesConsidered;
    }
}

size_t rei::render::GeometryRenderModule::BuildNextMeshBatch(const std::span<const FrameMesh> meshes,
    const size_t first, const i32 minOrder, const i32 maxOrder)
{
    const auto& object = meshes[first];
    if (!SharesModelAndMaterial(object, meshes[first + 1]) || !IsInPass(object, minOrder, maxOrder)) return 1;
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
    _meshBatches.push_back({first, count, offset, *variant, lights});
    return count;
}

void rei::render::GeometryRenderModule::RenderSceneMeshes(const std::span<const FrameMesh> meshes,
    const i32 minSortingOrder, const i32 maxSortingOrder, ModelUniformLocations& modelLocations)
{
    BuildMeshBatches(meshes, minSortingOrder, maxSortingOrder);
    for (size_t index = 0; index < _instanceMatrices.Size(); ++index)
    {
        const auto group = _instanceMatrices.Get(index);
        group.Geometry.UploadInstances(group.Transforms);
    }

    u64 individualDraws = 0;
    u64 instancedMeshes = 0;
    size_t batchIndex = 0;
    for (size_t index = 0; index < meshes.size();)
    {
        if (batchIndex < _meshBatches.size() && index == _meshBatches[batchIndex].FirstMesh)
        {
            const auto& batch = _meshBatches[batchIndex++];
            RenderMeshBatch(meshes[index], batch, modelLocations);
            index += batch.Count;
            instancedMeshes += batch.Count;
            continue;
        }

        const auto& object = meshes[index++];
        if (IsInPass(object, minSortingOrder, maxSortingOrder)) individualDraws += RenderMeshObject(object, modelLocations);
    }

    profiling::Count(profiling::markers::GEOMETRY_MESH_DRAWS.Id, individualDraws + _meshBatches.size());
    profiling::Count(profiling::markers::GEOMETRY_MESH_INSTANCES.Id, individualDraws + instancedMeshes);
    profiling::Count(profiling::markers::GEOMETRY_INSTANCED_DRAWS.Id, _meshBatches.size());
    profiling::Count(profiling::markers::GEOMETRY_INSTANCED_MESHES.Id, instancedMeshes);
    _meshBatches.clear();
    _instanceMatrices.Clear();
}

void rei::render::GeometryRenderModule::RenderMeshBatch(const FrameMesh& first, const MeshBatch& batch,
    ModelUniformLocations& modelLocations) const
{
    _lighting.ApplyLights(batch.Program, batch.Lights);
    SetModelMatrices(batch.Program, first.ModelMatrix, modelLocations);
    first.DrawMaterial.Use(batch.Program);
    first.ModelAsset.GetMeshes().front().RenderUploadedInstances(batch.MatrixOffset, batch.Count);
}

size_t rei::render::GeometryRenderModule::RenderMeshObject(const FrameMesh& object, ModelUniformLocations& modelLocations) const
{
    const auto& material = object.DrawMaterial;
    const auto& submeshes = object.ModelAsset.GetMeshes();
    SetObjectShaderData(material.GetShader(), object.ModelMatrix, &object.ModelAsset, object.Entity, modelLocations);
    material.Use();
    for (const auto& mesh : submeshes) mesh.Render();
    return submeshes.size();
}
