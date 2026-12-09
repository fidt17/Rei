#include "pch.h"
#include "GeometryMeshPass.h"

#include "Common/Profiling/ProfileMarkers.h"
#include "GeometryDrawState.h"
#include "Modules/Render/FrameMeshCollector.h"
#include "Modules/Render/Material/Material.h"
#include "Modules/Render/Model/Model.h"

namespace rei::render
{
    void GeometryMeshPass::Render(const std::span<const FrameMesh> meshes, const GeometrySortingRange range,
        const glm::mat4& view, GeometryDrawState& drawState, const bool lightingOnly)
    {
        _batches.Build(meshes, range, lightingOnly);
        const auto commands = _draws.Build(meshes, range, view, _batches);
        _batches.UploadMatrices();

        u64 individualDraws = 0;
        u64 instancedMeshes = 0;
        for (const auto& command : commands)
        {
            const auto& object = meshes[command.MeshIndex];
            if (command.Batch)
            {
                RenderBatch(object, *command.Batch, drawState);
                instancedMeshes += command.Batch->Members.size();
            }
            else
            {
                const auto& material = object.DrawMaterial;
                const auto& shader = material.GetShader();
                individualDraws += RenderMesh(object, material, lightingOnly ? shader.GetLightingOnlyVariant() : shader, drawState);
            }
        }

        const auto batchCount = _batches.GetBatchCount();
        profiling::Count(profiling::markers::GEOMETRY_MESH_DRAWS.Id, individualDraws + batchCount);
        profiling::Count(profiling::markers::GEOMETRY_MESH_INSTANCES.Id, individualDraws + instancedMeshes);
        profiling::Count(profiling::markers::GEOMETRY_INSTANCED_DRAWS.Id, batchCount);
        profiling::Count(profiling::markers::GEOMETRY_INSTANCED_MESHES.Id, instancedMeshes);
        _batches.Clear();
    }

    void GeometryMeshPass::RenderWithOverrideMaterial(const std::span<const FrameMesh> meshes, const Material& material,
        const GeometrySortingRange range, GeometryDrawState& drawState) const
    {
        for (const auto& mesh : meshes)
        {
            if (range.Contains(mesh.DrawMaterial.GetSortingOrder())) RenderMesh(mesh, material, material.GetShader(), drawState);
        }
    }

    void GeometryMeshPass::RenderBatch(const FrameMesh& first, const GeometryMeshBatches::Batch& batch, GeometryDrawState& drawState)
    {
        drawState.ApplyBatch(batch.Program, first.ModelMatrix, batch.Lights, drawState.ReceivesAmbientOcclusion(first.DrawMaterial));
        first.DrawMaterial.Use(batch.Program);
        first.ModelAsset.GetMeshes().front().RenderUploadedInstances(batch.MatrixOffset, batch.Members.size());
    }

    size_t GeometryMeshPass::RenderMesh(const FrameMesh& object, const Material& material, const Shader& shader, GeometryDrawState& drawState)
    {
        const auto& submeshes = object.ModelAsset.GetMeshes();
        drawState.ApplyObject(shader, object.ModelMatrix, object.ModelAsset.GetBounds(), object.Entity, drawState.ReceivesAmbientOcclusion(material));
        material.Use(shader);
        for (const auto& mesh : submeshes) mesh.Render();
        return submeshes.size();
    }
}
