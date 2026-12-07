#include "pch.h"
#include "GeometryMeshPass.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "GeometryDrawState.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"

namespace rei::render
{
    void GeometryMeshPass::Render(const std::span<const FrameMesh> meshes, const GeometrySortingRange range, GeometryDrawState& drawState)
    {
        const auto batches = _batches.Build(meshes, range);
        _batches.UploadMatrices();

        u64 individualDraws = 0;
        u64 instancedMeshes = 0;
        size_t batchIndex = 0;
        for (size_t index = 0; index < meshes.size();)
        {
            if (batchIndex < batches.size() && index == batches[batchIndex].FirstMesh)
            {
                const auto& batch = batches[batchIndex++];
                RenderBatch(meshes[index], batch, drawState);
                index += batch.Count;
                instancedMeshes += batch.Count;
                continue;
            }

            const auto& object = meshes[index++];
            if (range.Contains(object.DrawMaterial.GetSortingOrder())) individualDraws += RenderMesh(object, object.DrawMaterial, drawState);
        }

        profiling::Count(profiling::markers::GEOMETRY_MESH_DRAWS.Id, individualDraws + batches.size());
        profiling::Count(profiling::markers::GEOMETRY_MESH_INSTANCES.Id, individualDraws + instancedMeshes);
        profiling::Count(profiling::markers::GEOMETRY_INSTANCED_DRAWS.Id, batches.size());
        profiling::Count(profiling::markers::GEOMETRY_INSTANCED_MESHES.Id, instancedMeshes);
        _batches.Clear();
    }

    void GeometryMeshPass::RenderWithOverrideMaterial(const std::span<const FrameMesh> meshes, const Material& material,
        const GeometrySortingRange range, GeometryDrawState& drawState) const
    {
        for (const auto& mesh : meshes)
        {
            if (range.Contains(mesh.DrawMaterial.GetSortingOrder())) RenderMesh(mesh, material, drawState);
        }
    }

    void GeometryMeshPass::RenderBatch(const FrameMesh& first, const GeometryMeshBatches::Batch& batch, GeometryDrawState& drawState)
    {
        drawState.ApplyBatch(batch.Program, first.ModelMatrix, batch.Lights);
        first.DrawMaterial.Use(batch.Program);
        first.ModelAsset.GetMeshes().front().RenderUploadedInstances(batch.MatrixOffset, batch.Count);
    }

    size_t GeometryMeshPass::RenderMesh(const FrameMesh& object, const Material& material, GeometryDrawState& drawState)
    {
        const auto& submeshes = object.ModelAsset.GetMeshes();
        drawState.ApplyObject(material.GetShader(), object.ModelMatrix, object.ModelAsset.GetBounds(), object.Entity);
        material.Use();
        for (const auto& mesh : submeshes) mesh.Render();
        return submeshes.size();
    }
}
