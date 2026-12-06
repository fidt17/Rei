#pragma once
#include "Ecs/Entity.h"
#include "Lighting/LightShaderBindings.h"
#include "Modules/Render/Batching/MeshBatchBuilder.h"
#include <span>
#include <unordered_map>
#include <vector>

namespace rei
{
    class Transform;
}

namespace rei::assets
{
    template <typename T> struct AssetRef;
}

namespace rei::render
{
    class CameraModule;
    class FrameModelMatrices;
    struct FrameMesh;
    class LightingRenderModule;
    class Material;
    class Model;
    class Shader;

    class GeometryRenderModule
    {
    public:
        GeometryRenderModule(const CameraModule& camera, const LightingRenderModule& lighting, FrameModelMatrices& modelMatrices);

        void RenderScene(std::span<const FrameMesh> meshes, i32 minSortingOrder, i32 maxSortingOrder);
        void Render(i32 minSortingOrder, i32 maxSortingOrder) const;
        void RenderWithOverrideMaterial(const assets::AssetRef<Material>& material) const;

    private:
        struct MeshBatch
        {
            size_t FirstMesh;
            size_t Count;
            size_t MatrixOffset;
            const Shader& Program;
            LightShaderBindings::ObjectLights Lights;
        };

        using ModelUniformLocations = std::unordered_map<u64, i32>;

        template <typename TRenderer>
        void RenderComponents(i32 minSortingOrder, i32 maxSortingOrder, ModelUniformLocations& modelLocations) const;
        void RenderMeshesWithOverrideMaterial(const assets::AssetRef<Material>& material, ModelUniformLocations& modelLocations) const;
        void RenderSpritesWithOverrideMaterial(const assets::AssetRef<Material>& material, ModelUniformLocations& modelLocations) const;
        void SetObjectShaderData(const Shader& shader, const Transform& transform, const assets::AssetRef<Model>& model,
            ecs::Entity entity, ModelUniformLocations& modelLocations) const;

        void SetObjectShaderData(const Shader& shader, const glm::mat4& modelMatrix, const Model* model,
            ecs::Entity entity, ModelUniformLocations& modelLocations) const;

        void RenderSceneMeshes(std::span<const FrameMesh> meshes, i32 minSortingOrder, i32 maxSortingOrder, ModelUniformLocations& modelLocations);
        void BuildMeshBatches(std::span<const FrameMesh> meshes, i32 minSortingOrder, i32 maxSortingOrder);
        size_t BuildNextMeshBatch(std::span<const FrameMesh> meshes, size_t first, i32 minSortingOrder, i32 maxSortingOrder);
        size_t CountCompatibleMeshes(std::span<const FrameMesh> meshes, const Shader& shader, const LightShaderBindings::ObjectLights& firstLights) const;
        void RenderMeshBatch(const FrameMesh& first, const MeshBatch& batch, ModelUniformLocations& modelLocations) const;
        size_t RenderMeshObject(const FrameMesh& object, ModelUniformLocations& modelLocations) const;
        void SetModelMatrices(const Shader& shader, const glm::mat4& modelMatrix, ModelUniformLocations& modelLocations) const;

        const CameraModule& _camera;
        const LightingRenderModule& _lighting;
        FrameModelMatrices& _modelMatrices;
        MeshBatchBuilder _instanceMatrices;
        std::vector<MeshBatch> _meshBatches;
    };
}
